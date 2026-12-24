#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentProjectile.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Layout/Children.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitParticipantActor.h"
#include "UI/Recovery/ExperimentRecoveryWidget.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeWorldComponent.h"

bool QueueLateAftermath(FAutomationTestBase&,AExperimentWorldDirector&);
bool QueueMagicTownCompletion(FAutomationTestBase&,AExperimentWorldDirector&);

namespace WorldRestart
{
using Phase=experiment::ExperimentPhase;
using Status=EExperimentRecoveryState;

TSharedPtr<SButton> FindNext(const TSharedRef<SWidget>& Node)
{
    if (!Node->GetVisibility().IsVisible() || !Node->IsEnabled()) return {};
    if (Node->GetType()==FName(TEXT("SButton")))
    {
        const auto Button=StaticCastSharedRef<SButton>(Node);
        const auto Label=Button->GetContent();
        if (Label->GetType()==FName(TEXT("STextBlock")) &&
            StaticCastSharedRef<STextBlock>(Label)->GetText().ToString()==TEXT("开始新的一轮")) return Button;
        return {};
    }
    auto* Children=Node->GetChildren();
    for (int32 I=0;I<Children->Num();++I)
        if (auto Found=FindNext(Children->GetChildAt(I))) return Found;
    return {};
}

TSharedPtr<SButton> NextAction(AExperimentPlayerController& PC)
{
    for (TObjectIterator<UExperimentRecoveryWidget> It;It;++It)
        if (It->IsInViewport() && It->GetOwningPlayer()==&PC)
            if (auto Button=FindNext(It->TakeWidget())) return Button;
    return {};
}

template<class Actor>
int32 Count(UWorld* World)
{
    int32 N=0;
    for (TActorIterator<Actor> It(World);It;++It) ++N;
    return N;
}

struct FStart
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    uint64 Run{};
    FVector Spawn{};
    FRotator View{};
    TArray<double> Health;
    TArray<FGrassLayout> Grass;
    TArray<FTransform> Wood;
    bool bFirstPerson{};
};

class FCheckRun final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TSharedRef<FStart> Initial;
    enum class EStep { Remember, Terminal, Restart, Walk, Release };
    EStep Step;
    const bool bVictory;
    double Deadline{},WaitSince{};
    uint64 NewRun{},LastStep{},AudioRevision{};
    TArray<uint8> Record;
    bool bHeld{};

    bool Fail(const FString& Reason)
    {
        Walk(false);
        Test.AddError(FString::Printf(TEXT("Restart stage=%d run=%llu next=%llu: %s"),
            int32(Step),Initial->Run,NewRun,*Reason));
        return true;
    }

    void Walk(bool bDown)
    {
        if (bHeld==bDown || !Initial->World.IsValid()) return;
        auto* V=Initial->World->GetGameViewport();
        if (!V || !V->Viewport) return;
        V->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,bDown ? IE_Pressed : IE_Released,
            bDown ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,V->Viewport));
        bHeld=bDown;
    }

    bool CheckRecord(bool bBefore)
    {
        const FString Root=FPaths::ProjectSavedDir()/TEXT("Experiment/001");
        const FString Name=LexToString(Initial->Run)+TEXT(".jsonl");
        TArray<FString> Files;
        IFileManager::Get().FindFiles(Files,*(Root/TEXT("Results/*.jsonl")),true,false);
        TArray<uint8> Bytes;
        if (Files.Num()!=1 || Files[0]!=Name ||
            !FFileHelper::LoadFileToArray(Bytes,*(Root/TEXT("Results")/Name)) || Bytes.IsEmpty()) return false;
        if (bBefore) { Record=MoveTemp(Bytes); return true; }
        // The previous writer must be gone. Verify its history under a fresh
        // lease, including the terminal bytes the player actually saw exported.
        FExperimentCheckpointStore Store;
        TOptional<FVerifiedCommittedCheckpoint> Head;
        FCheckpointEnvelope Cut;
        return Bytes==Record && Store.AcquireExistingRunLease(Root/TEXT("Runs"),Initial->Run) &&
            Store.LoadVerified({},Head)==ECheckpointHistory::Verified && Head && Head->Get().IsTerminal() &&
            FExperimentSnapshotCodec::DecodeVerified(*Head,Cut) && Cut.Barrier.run==Initial->Run &&
            Cut.Session.state.phase==Phase::Ended && Cut.CommittedResultLine==Record &&
            !Cut.Session.state.technicallyEndedAt && Cut.Session.state.rescueResult &&
            Cut.Session.state.rescueResult->succeeded==bVictory;
    }

    bool InspectRescue(AExperimentWorldDirector& D,AExperimentPlayerController& PC,AExperimentCharacter& Hero,
        uint64 Run,const FPlayerAimFrame& Camera)
    {
        auto* World=D.GetWorld();
        auto* AI=D.GetEncounter();
        auto* Nav=D.GetWorldNavigation();
        const auto& Live=D.GetEnvironment()->ReadEnvironment();
        const auto Key=Hero.PlayerMovement()->GetMotionKey();
        if (!D.IsBootstrapAssembled() || !D.GetCombatWorld()->IsCombatReady() ||
            !Hero.ConsumeAttack.IsBoundToObject(D.GetCombatWorld()) || Key.Run!=Run || Key.RecoveryGeneration ||
            Camera.Binding!=Key || !AI->IsReady() || !AI->GetChild() || AI->GetGoblins().Num()!=5 ||
            Count<ASphericalWorldRoot>(World)!=1 || Count<AExperimentCharacter>(World)!=1 || Count<AGoblinCharacter>(World)!=5 ||
            Count<AEncounterChild>(World)!=1 || Count<AExperimentProjectile>(World) ||
            Count<ARevisitParticipantActor>(World) || D.GetRevisitLayout()->CapturePreparedLayout() ||
            D.IsTownCovered() || !D.GetActiveTownTextId().IsEmpty() || PC.IsMapInspecting() ||
            PC.IsAiming(EPlayerAttack::Fireball) || !Nav->GetPublishedRevision()) return false;
        TArray<double> Health;
        auto Actors=AI->GetGoblins();
        Actors.Add(AI->GetChild());
        Actors.Add(&Hero);
        for (auto* Actor:Actors)
        {
            const auto* Vital=IsValid(Actor) ? Actor->FindComponentByClass<UExperimentCombatantComponent>() : nullptr;
            if (!Vital || !Vital->IsAlive() || Vital->GetBinding().Run!=Run ||
                Vital->GetBinding().RecoveryGeneration || Vital->IsAirborneAfterParry()) return false;
            Health.Add(Vital->CaptureState().State.health);
        }
        if (!D.GetForest()->IsForestReady() || !D.GetEnvironment()->IsEnvironmentReady() ||
            D.GetEnvironment()->ReadOutcome() || Live.Mode!=EEnvironmentMode::Live || Live.Lease.Run!=Run ||
            Live.Lease.Recovery || Live.Lease.Epoch!=1 || Live.Clock.schedule!=experiment::RainSchedule::Rescue ||
            Live.Clock.rainEvents || !Live.History.empty() || Live.Layout.IsEmpty() ||
            Count<AGrassPatchActor>(World)!=Live.Layout.Num() || Live.Materials.size()<=size_t(Live.Layout.Num())) return false;
        for (const auto& Fuel:Live.Materials)
            if (Fuel.remaining!=Fuel.capacity || Fuel.intensity || Fuel.charred || Fuel.wetness) return false;
        TArray<FTransform> Wood;
        for (TActorIterator<ATreeMaterialActor> It(World);It;++It)
        {
            const auto& K=It->CaptureMaterial().Key;
            if (D.GetForest()->FindMaterialActor(K.entity)!=*It ||
                !Nav->MatchesObstacle(K.entity,K.generation,K.geometryRevision,K.poseRevision)) return false;
            Wood.Add(It->GetActorTransform());
        }
        if (Wood.IsEmpty()) return false;
        if (Step==EStep::Remember)
        {
            Initial->Run=Run;
            Initial->Spawn=Hero.GetActorLocation();
            Initial->View=PC.GetControlRotation();
            if (Camera.bFirstPerson) return false;
            Initial->bFirstPerson=Camera.bFirstPerson;
            Initial->Health=MoveTemp(Health);
            Initial->Grass=Live.Layout;
            Initial->Wood=MoveTemp(Wood);
            return true;
        }
        if (Initial->Wood.Num()!=Wood.Num()) return false;
        for (const auto& Tree:Initial->Wood)
            if (!Wood.ContainsByPredicate([&](const auto& Pose){ return Tree.Equals(Pose,.01); })) return false;
        return Health==Initial->Health && Live.Layout==Initial->Grass && Camera.bFirstPerson==Initial->bFirstPerson &&
            Hero.GetActorLocation().Equals(Initial->Spawn,5.) && PC.GetControlRotation().Equals(Initial->View,1.);
    }

public:
    FCheckRun(FAutomationTestBase& In,TSharedRef<FStart> Start,bool bTerminal,bool bSuccess)
        : Test(In),Initial(Start),Step(bTerminal ? EStep::Terminal : EStep::Remember),bVictory(bSuccess) {}
    ~FCheckRun() { Walk(false); }

    bool Update() override
    {
        if (Test.HasAnyErrors()) return true;
        auto* World=Initial->World.Get();
        auto* D=Initial->Director.Get();
        auto* PC=Initial->Player.Get();
        if (!World || !D || !PC || World!=D->GetWorld() || World!=PC->GetWorld() ||
            World->GetFirstPlayerController()!=PC || D->GetGameInstance()->GetWorld()!=World)
            return Fail(TEXT("World, director or local controller replaced"));
        auto* Host=D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* Save=Host ? Host->GetRecoveryCoordinator() : nullptr;
        const double Now=FPlatformTime::Seconds();
        if (!Deadline) Deadline=Now+45.;
        if (Now>Deadline || !Save || !Host->View() || Save->GetState()==Status::RecoveryPaused ||
            Save->GetState()==Status::ExportPaused)
            return Fail(Save ? FString::Printf(TEXT("Storage=%d %s"),int32(Save->GetState()),*Save->GetLastDiagnostic())
                : TEXT("No recovery coordinator"));
        const auto State=Host->View().GetValue();
        const auto Run=State.runId;
        if (!Run || !Host->IsCurrentBinding(D,Run)) return Fail(TEXT("Lost active run"));
        if (Step==EStep::Terminal)
        {
            if (Run!=Initial->Run || State.phase!=Phase::Ended || Save->GetState()!=Status::Terminal ||
                !Save->CanBeginNewRun() || Save->AllowsGameplay() || !PC->IsMoveInputIgnored() ||
                !PC->IsLookInputIgnored() || (bVictory && Host->GetAudioSettings().Voice!=0.f))
                return Fail(TEXT("Terminal run changed before player confirmation"));
            if (!WaitSince) WaitSince=Now;
            if (Now-WaitSince<.6) return false;
            const auto Button=NextAction(*PC);
            auto* Local=PC->GetLocalPlayer();
            if (!Button || !Local || !Local->GetSlateUser() || !CheckRecord(true))
                return Fail(TEXT("Missing terminal UI or sole exported result"));
            AudioRevision=Host->GetAudioSettings().Revision;
            const auto User=Local->GetSlateUser();
            auto& Slate=FSlateApplication::Get();
            Slate.SetUserFocus(User->GetUserIndex(),Button,EFocusCause::Navigation);
            if (User->GetFocusedWidget()!=Button) return Fail(TEXT("Next-run button not focusable"));
            const FKeyEvent Enter(EKeys::Enter,FModifierKeysState(),User->GetUserIndex(),false,0,0);
            Slate.ProcessKeyDownEvent(Enter);
            Slate.ProcessKeyUpEvent(Enter);
            Step=EStep::Restart;
            return false;
        }
        if (Step!=EStep::Remember)
        {
            if (Run==Initial->Run && !NewRun) return false;
            if (!NewRun) NewRun=Run;
            if (Run!=NewRun || Host->IsCurrentBinding(D,Initial->Run) || Save->CanBeginNewRun() ||
                Host->GetAudioSettings().Revision!=AudioRevision || (bVictory && Host->GetAudioSettings().Voice!=0.f))
                return Fail(TEXT("Stale run, repeated restart or changed user audio levels"));
        }
        if (State.phase==Phase::Preparing)
        {
            if (State.worldStartedAt || (!Save->HasInitialBaseline() && Save->AllowsGameplay()))
                return Fail(TEXT("Started before the fresh baseline"));
            return false;
        }
        if (State.phase!=Phase::Rescue || State.recoveryGeneration || !State.worldStartedAt ||
            !Save->HasInitialBaseline() || State.threatDiscoveredAt || State.firstAttackAt ||
            State.revisitStartedAt || State.revisitCompletedAt || State.swordUsed || State.magicUsed ||
            State.crowdContentDelivered || State.teacherRecallDelivered || Host->LockedRescueMethod(D,Run))
            return Fail(TEXT("Rescue inherited state or lacks a baseline"));
        auto* Hero=Cast<AExperimentCharacter>(PC->GetPawn());
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        if (!Save->AllowsGameplay() || !PC->HasGameplayControl() || !Hero || !Hero->CanPlay() ||
            !Hero->PlayerMovement()->IsMotionGrounded() || !Camera || !Camera->GetFinalAim()) return false;
        const auto& Audio=D->GetWorldAudio()->GetCommittedFrame();
        if (!Audio.Serial || !Audio.bAudible || Audio.World!=FWorldAudioBinding{Run,1,0}) return false;
        if (Step==EStep::Remember || Step==EStep::Restart)
        {
            if (!InspectRescue(*D,*PC,*Hero,Run,*Camera->GetFinalAim()))
                return Fail(TEXT("Initial actors, health, camera, terrain, environment or navigation differ"));
            if (Step==EStep::Remember) return true;
            if (NextAction(*PC) || PC->IsMoveInputIgnored() || PC->IsLookInputIgnored() || !CheckRecord(false))
                return Fail(TEXT("Terminal UI, input block or result history did not survive the transition correctly"));
            LastStep=D->GetEnvironment()->ReadEnvironment().Step;
            WaitSince=Now;
            Step=EStep::Walk;
        }
        if (Step==EStep::Walk)
        {
            if (Now-WaitSince<.15) return false;
            Walk(true);
            if (FVector::Dist(Hero->GetActorLocation(),Initial->Spawn)<25.) return false;
            Walk(false);
            Step=EStep::Release;
            return false;
        }
        if (D->GetEnvironment()->ReadEnvironment().Step<=LastStep || !CheckRecord(false))
            return Fail(TEXT("World failed to advance or terminal history changed after movement"));
        Test.AddInfo(FString::Printf(TEXT("Retained terminal %llu and moved in fresh rescue %llu on the same world"),
            Initial->Run,NewRun));
        return true;
    }
};

bool Queue(FAutomationTestBase& Test,bool bVictory)
{
    FString Dir;
    if (!FParse::Value(FCommandLine::Get(),TEXT("UserDir="),Dir) || Dir.IsEmpty() ||
        !FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()),
            FPaths::ConvertRelativePathToFull(Dir))) return false;
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || Context.WorldType!=EWorldType::Game || !World->GetGameViewport()) continue;
        auto* PC=Cast<AExperimentPlayerController>(World->GetFirstPlayerController());
        if (!PC) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            const auto Start=MakeShared<FStart>();
            Start->World=World;
            Start->Director=*It;
            Start->Player=PC;
            ADD_LATENT_AUTOMATION_COMMAND(FCheckRun(Test,Start,false,bVictory));
            if (!(bVictory ? QueueMagicTownCompletion(Test,**It) : QueueLateAftermath(Test,**It))) return false;
            ADD_LATENT_AUTOMATION_COMMAND(FCheckRun(Test,Start,true,bVictory));
            return true;
        }
    }
    Test.AddError(TEXT("Expected an isolated normal game viewport"));
    return false;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRestartAfterFailure,"UEgame.B12.World.RestartAfterFailure",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FRestartAfterFailure::RunTest(const FString&) { return WorldRestart::Queue(*this,false); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRestartAfterSuccess,"UEgame.B12.World.RestartAfterSuccess",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FRestartAfterSuccess::RunTest(const FString&) { return WorldRestart::Queue(*this,true); }
#endif
