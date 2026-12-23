#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformProcess.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Layout/Children.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "UObject/UObjectIterator.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentCheckpointParticipant.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "UI/Recovery/ExperimentRecoveryWidget.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinCheckpointParticipant.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Player/PlayerCheckpointParticipant.h"
#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeCheckpointParticipant.h"

namespace {
using Status=EExperimentRecoveryState;
using Domain=experiment::checkpoint::Domain;

TSharedPtr<SButton> FindRunAction(const TSharedRef<SWidget>& Node,const FString& Label)
{
    if (!Node->GetVisibility().IsVisible()) return {};
    if (Node->GetType()==FName(TEXT("SButton")))
    {
        const auto Button=StaticCastSharedRef<SButton>(Node);
        const auto Content=Button->GetContent();
        if (Button->IsEnabled() && Content->GetType()==FName(TEXT("STextBlock")) &&
            StaticCastSharedRef<STextBlock>(Content)->GetText().ToString()==Label) return Button;
        return {};
    }
    auto* Children=Node->GetChildren();
    for (int32 I=0;I<Children->Num();++I)
        if (auto Result=FindRunAction(Children->GetChildAt(I),Label)) return Result;
    return {};
}

}

bool SelectStoredExperimentRunForTest(AExperimentPlayerController& Controller,uint64 Run)
{
    auto* Player=Controller.GetLocalPlayer();
    if (!Player || !Player->GetSlateUser()) return false;
    const auto User=Player->GetSlateUser();
    for (TObjectIterator<UExperimentRecoveryWidget> It;It;++It)
    {
        if (!It->IsInViewport() || It->GetOwningPlayer()!=&Controller) continue;
        const auto Button=FindRunAction(It->TakeWidget(),TEXT("继续轮次  ")+LexToString(Run));
        if (!Button) continue;
        auto& Slate=FSlateApplication::Get();
        Slate.SetUserFocus(User->GetUserIndex(),Button,EFocusCause::Navigation);
        if (User->GetFocusedWidget()!=Button) return false;
        const FKeyEvent Enter(EKeys::Enter,FModifierKeysState(),User->GetUserIndex(),false,0,0);
        Slate.ProcessKeyDownEvent(Enter);
        Slate.ProcessKeyUpEvent(Enter);
        return true;
    }
    return false;
}

namespace {
template<class Value>
std::optional<Value> ReadSection(const FCheckpointEnvelope& Source,Domain Owner)
{
    const auto* Part=Source.Domains.FindByPredicate([&](const auto& D){return D.Version.domain==Owner;});
    if (!Part) return {};
    return Value::Decode(Part->Data);
}

// Two normal-map game processes use the same isolated -UserDir and separate
// automation reports. The writer leaves its verified run for the real menu.
class FEncounterProcess final : public IAutomationLatentCommand
{
public:
    FEncounterProcess(FAutomationTestBase& In,AExperimentWorldDirector& InDirector,bool bRead,
                      FString InReceipt) : Test(In),Director(&InDirector),bResume(bRead),
        Receipt(MoveTemp(InReceipt)),Deadline(FPlatformTime::Seconds()+90.) {}

    bool Update() override
    {
        if (!Director.IsValid()) return Fail(TEXT("Normal map director was destroyed"));
        auto* Host=Director->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* PC=Cast<AExperimentPlayerController>(Director->GetWorld()->GetFirstPlayerController());
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* Recovery=Host ? Host->GetRecoveryCoordinator() : nullptr;
        if (!Host || !PC || !Hero || FPlatformTime::Seconds()>Deadline)
            return Fail(TEXT("No live player or readiness timed out"));
        if (bResume && Stage==0)
        {
            if (Recovery || !ReadDisk() || !SelectStoredExperimentRunForTest(*PC,Run))
                return Fail(TEXT("Cannot select verified source"));
            Recovery=Host->GetRecoveryCoordinator();
            if (!Recovery || Recovery->GetState()!=Status::AwaitingContinue || Recovery->AllowsGameplay())
                return Fail(TEXT("The selected run was not initially closed"));
            ++Stage;
            return false;
        }
        if (!Recovery || !Host->View()) return Fail(TEXT("Missing recovery coordinator"));
        const auto State=Recovery->GetState();
        if (State==Status::RecoveryPaused || State==Status::ExportPaused)
            return Fail(*Recovery->GetLastDiagnostic());
        auto* World=Director->GetEnvironment();
        auto* Trees=Director->GetForest();
        auto* Nav=Director->GetWorldNavigation();
        auto* AI=Director->GetEncounter();
        auto* Combat=Director->GetCombatWorld();
        if (!World || !Trees || !Nav || !AI || !Combat) return Fail(TEXT("Incomplete normal-map owners"));
        const auto View=Host->View().GetValue();
        const auto& Live=World->ReadEnvironment();
        const auto Ready=[&]()
        {
            return Director->IsBootstrapAssembled() && PC->IsPlayerControlReady() && AI->IsReady() &&
                AI->GetChild() && AI->GetGoblins().Num()==5 && Combat->IsCombatReady() &&
                Trees->IsForestReady() && World->IsEnvironmentReady() && Nav->GetPublishedRevision() &&
                !Live.Layout.IsEmpty() && Live.Materials.size()>size_t(Live.Layout.Num());
        };
        if (!bResume)
        {
            if (!Recovery->AllowsGameplay() || !Hero->CanPlay() || !Hero->PlayerMovement()->IsMotionGrounded())
                return false;
            if (View.recoveryGeneration || View.phase!=experiment::ExperimentPhase::Rescue || !Ready())
                return Fail(TEXT("Writer is not a fresh playable rescue"));
            if (!Stage)
            {
                if (!Live.Step || Live.Clock.seconds<=0.) return false;
                Run=View.runId;
                Revision=Live.Revision;
                if (!Recovery->RequestCheckpoint()) return Fail(TEXT("Writer checkpoint request rejected"));
                ++Stage;
                return false;
            }
            if (View.runId!=Run || !Revision) return Fail(TEXT("Run changed while writing"));
            const FString Record=FString::Printf(TEXT("%u %llu %llu"),FPlatformProcess::GetCurrentProcessId(),Run,Revision);
            Test.TestTrue(TEXT("The first process completed the playable checkpoint before emitting its receipt"),
                FFileHelper::SaveStringToFile(Record,*Receipt,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
                    &IFileManager::Get(),FILEWRITE_NoReplaceExisting));
            return true;
        }
        if (View.runId!=Run) return Fail(TEXT("The menu opened another run"));
        if (Stage==1)
        {
            if (State==Status::AwaitingContinue) return false;
            // The first Restore tick is before the coordinator cancels the
            // initial bindings. Both navigation builds must already be done.
            if (State!=Status::Restore || Recovery->AllowsGameplay() || !Ready() || Live.Lease.Recovery ||
                !Nav->GetPublishedRevision()) return Fail(TEXT("Inventory preflight ran before complete world assembly"));
            ++Stage;
            return false;
        }
        if (Stage==2)
        {
            if (Recovery->AllowsGameplay()) return Fail(TEXT("Early activation without a verified continuation"));
            if (State!=Status::Activate) return false;
            if (!Ready() || !View.recoveryGeneration || View.recoveryGeneration!=Live.Lease.Recovery ||
                Hero->PlayerMovement()->GetMotionKey().RecoveryGeneration!=View.recoveryGeneration ||
                !Director->GetSnapshotComponent()->VerifyRestoredCut(true) ||
                !Hero->GetActorLocation().Equals(Player->Location,.05) || Live.Clock!=Environment->Runtime.Clock ||
                Live.Materials!=Environment->Runtime.Materials || Live.Bindings!=Environment->Runtime.Bindings ||
                Live.History!=Environment->Runtime.History || Live.Revision!=Environment->Runtime.Revision ||
                Live.Step!=Environment->Runtime.Step || Live.Group!=Environment->Runtime.Group)
                return Fail(TEXT("Restored player or committed environment prefix does not match the disk source"));
            const auto Agents=AI->GetGoblins();
            if (!AI->GetChild()->GetActorLocation().Equals(Encounter->Members[0].Location,.05))
                return Fail(TEXT("Child pose did not survive restart"));
            for (int32 I=0;I<Agents.Num();++I)
                if (!Agents[I]->GetActorLocation().Equals(Encounter->Members[I+1].Location,.05))
                    return Fail(TEXT("Goblin pose did not survive restart"));
            for (const auto& Item:Wood->Trees)
            {
                const auto Key=Item.State.Key;
                auto* Tree=Trees->FindMaterialActor(Key.entity);
                if (!Tree || !Tree->GetActorTransform().Equals(Item.Pose) ||
                    !Nav->MatchesObstacle(Key.entity,Key.generation,Key.geometryRevision,Key.poseRevision))
                    return Fail(TEXT("Restored tree is missing from current Recast geometry"));
            }
            ++Stage;
            return false;
        }
        if (!Recovery->AllowsGameplay() || !Hero->CanPlay() || Live.Clock.seconds<=Environment->Runtime.Clock.seconds)
            return false;
        Test.TestTrue(TEXT("Only the activated rescue advances beyond the exact saved prefix"),
            View.phase==experiment::ExperimentPhase::Rescue && PC->HasGameplayControl() && Ready() &&
            Live.Lease.Run==Run && Live.Step>Environment->Runtime.Step && Live.Revision>Environment->Runtime.Revision);
        return true;
    }

private:
    bool ReadDisk()
    {
        FString Record;
        TArray<FString> Fields;
        uint32 Pid{};
        if (IFileManager::Get().FileSize(*Receipt)>128 || !FFileHelper::LoadFileToString(Record,*Receipt) ||
            Record.ParseIntoArrayWS(Fields)!=3 || !LexTryParseString(Pid,*Fields[0]) || !Pid ||
            Pid==FPlatformProcess::GetCurrentProcessId() || !LexTryParseString(Run,*Fields[1]) || !Run ||
            !LexTryParseString(Revision,*Fields[2]) || !Revision) return false;
        FExperimentCheckpointStore Store;
        TOptional<FVerifiedCommittedCheckpoint> Head;
        FCheckpointEnvelope Source;
        if (!Store.AcquireExistingRunLease(FPaths::ProjectSavedDir()/TEXT("Experiment/001/Runs"),Run) ||
            Store.LoadVerified({},Head)!=ECheckpointHistory::Verified || !Head || Head->Get().IsTerminal() ||
            !FExperimentSnapshotCodec::DecodeVerified(*Head,Source) || Source.Barrier.run!=Run ||
            Source.Session.state.phase!=experiment::ExperimentPhase::Rescue || Source.Barrier.recoveryGeneration)
            return false;
        Player=ReadSection<FPlayerCheckpointValue>(Source,Domain::Player);
        Environment=ReadSection<FEnvironmentCheckpointValue>(Source,Domain::Environment);
        Encounter=ReadSection<FGoblinCheckpointValue>(Source,Domain::Encounter);
        Wood=ReadSection<FTreeCheckpointValue>(Source,Domain::Trees);
        return Player && Environment && Encounter && Wood && !Wood->Trees.IsEmpty() &&
            Environment->Runtime.Revision>=Revision && Environment->Runtime.Clock.seconds>0 &&
            Encounter->Members.Num()==6 && Environment->Capture==Source.Barrier.captureId &&
            Wood->Capture==Environment->Capture && Player->Capture==Environment->Capture &&
            Encounter->Capture==Environment->Capture;
    }
    bool Fail(const TCHAR* Detail)
    {
        Test.AddError(FString::Printf(TEXT("Cold start stage %d: %s"),Stage,Detail));
        return true;
    }
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    bool bResume{};
    FString Receipt;
    double Deadline{};
    uint64 Run{},Revision{};
    int32 Stage{};
    std::optional<FPlayerCheckpointValue> Player;
    std::optional<FEnvironmentCheckpointValue> Environment;
    std::optional<FGoblinCheckpointValue> Encounter;
    std::optional<FTreeCheckpointValue> Wood;
};

bool StartProcessCase(FAutomationTestBase& Test,bool bResume)
{
    FString Id,UserDir;
    FGuid Token;
    const auto Saved=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
    if (!FParse::Value(FCommandLine::Get(),TEXT("ExperimentTestRun="),Id) ||
        !FGuid::ParseExact(Id,EGuidFormats::Digits,Token) || !Token.IsValid() ||
        !FParse::Value(FCommandLine::Get(),TEXT("UserDir="),UserDir) || UserDir.IsEmpty() ||
        !FPaths::IsUnderDirectory(Saved,FPaths::ConvertRelativePathToFull(UserDir))) return false;
    const auto Receipt=Saved/(TEXT("Encounter-")+Id+TEXT(".txt"));
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || Context.WorldType!=EWorldType::Game || !World->GetGameViewport()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FEncounterProcess(Test,**It,bResume,Receipt));
            return true;
        }
    }
    return false;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncounterProcessWrite,"UEgame.B09.ColdStart.Write",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FEncounterProcessWrite::RunTest(const FString&) { return StartProcessCase(*this,false); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncounterProcessResume,"UEgame.B09.ColdStart.Resume",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FEncounterProcessResume::RunTest(const FString&) { return StartProcessCase(*this,true); }
#endif
