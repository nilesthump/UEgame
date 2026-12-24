#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Revisit/RevisitTestPlayer.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitConfig.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

bool QueueMagicRescueVictory(FAutomationTestBase&,AExperimentWorldDirector&);
bool QueueSwordRescueVictory(FAutomationTestBase&,AExperimentWorldDirector&);
bool QueueMixedRescueVictory(FAutomationTestBase&,AExperimentWorldDirector&);

namespace
{
using namespace experiment;

// Run in a fresh normal-map process. The camera may be steered by the test,
// but only viewport movement can put the player in either speaker's range.
class FWalkTown final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    RescueMethod Branch;
    double Deadline{};
    bool bWalking{},bSawCrowd{},bSawTeacher{};
    uint64 FirstPlayback{};
    int32 NeutralFrames{2};

    void Walk(bool bDown)
    {
        if (bWalking==bDown || !Director.IsValid()) return;
        auto* V=Director->GetWorld()->GetGameViewport();
        if (!V || !V->Viewport) return;
        V->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,bDown ? IE_Pressed : IE_Released,
            bDown ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,V->Viewport));
        bWalking=bDown;
    }

    bool Fail(const FString& Why)
    {
        Walk(false);
        Test.AddError(Why);
        return true;
    }

    bool Exported(uint64 Run)
    {
        const FString Id=LexToString(Run);
        const FString Path=FPaths::ProjectSavedDir()/TEXT("Experiment/001/Results")/(Id+TEXT(".jsonl"));
        TArray<FString> Lines;
        TSharedPtr<FJsonObject> Record;
        if (!FFileHelper::LoadFileToStringArray(Lines,*Path) || Lines.Num()!=1 ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Lines[0]),Record) || !Record)
            return false;
        const TCHAR* Expected=Branch==RescueMethod::Magic ? TEXT("Magic") :
            Branch==RescueMethod::Sword ? TEXT("Sword") : TEXT("Mixed");
        FGuid Commit,Result;
        return Record->GetStringField(TEXT("RunId"))==Id &&
            FGuid::ParseExact(Record->GetStringField(TEXT("CommitId")),EGuidFormats::Digits,Commit) && Commit.IsValid() &&
            FGuid::ParseExact(Record->GetStringField(TEXT("ResultId")),EGuidFormats::Digits,Result) && Result.IsValid() &&
            Record->GetStringField(TEXT("Ending"))==TEXT("Normal") &&
            Record->GetStringField(TEXT("FinalBranch"))==Expected &&
            Record->GetStringField(TEXT("LockedTeacherBranch"))==Expected &&
            Record->GetBoolField(TEXT("MagicUsed"))==(Branch!=RescueMethod::Sword) &&
            Record->GetBoolField(TEXT("SwordUsed"))==(Branch!=RescueMethod::Magic) &&
            Record->GetBoolField(TEXT("CrowdContentDelivered")) &&
            Record->GetBoolField(TEXT("TeacherRecallDelivered"));
    }

public:
    FWalkTown(FAutomationTestBase& In,AExperimentWorldDirector& D,RescueMethod Method)
        :Test(In),Director(&D),Branch(Method){}
    ~FWalkTown() { Walk(false); }

    bool Update() override
    {
        if (Test.HasAnyErrors()) return true;
        auto* D=Director.Get();
        auto* PC=D ? Cast<AExperimentPlayerController>(D->GetWorld()->GetFirstPlayerController()) : nullptr;
        auto* Pawn=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* Host=D ? D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>() : nullptr;
        auto* Save=Host ? Host->GetRecoveryCoordinator() : nullptr;
        if (!Save || !Pawn || !Host->View()) return Fail(TEXT("Lost the normal player or persistence binding"));
        const auto State=Host->View().GetValue();
        const auto Stage=Save->GetState();
        const auto Now=FPlatformTime::Seconds();
        if (!Deadline)
        {
            Deadline=Now+70.;
            RevisitTest::RestoreLocalWindow(*D->GetWorld());
            // Select the supported text-only mode via the normal settings intent.
            auto Audio=Host->GetAudioSettings();
            Audio.Voice=0.f;
            if (!Host->ApplyAudioSettingsIntent(PC->GetLocalPlayer(),Audio)) return Fail(TEXT("Mute rejected"));
        }
        if (Now>Deadline || Stage==EExperimentRecoveryState::RecoveryPaused || Stage==EExperimentRecoveryState::ExportPaused)
            return Fail(FString::Printf(TEXT("Town phase=%d storage=%d position=%s crowd=%d teacher=%d %s"),
                int32(State.phase),int32(Stage),*Pawn->GetActorLocation().ToCompactString(),
                bSawCrowd,bSawTeacher,*Save->GetLastDiagnostic()));
        if (State.phase==ExperimentPhase::Ended)
        {
            Walk(false);
            if (!State.revisitCompletedAt || !State.crowdContentDelivered || !State.teacherRecallDelivered ||
                !bSawCrowd || !bSawTeacher) return Fail(TEXT("Premature end without both visible conversations"));
            if (Stage!=EExperimentRecoveryState::Terminal) return false;
            Test.TestTrue(TEXT("A single terminal result retains both deliveries and the original branch"),Exported(State.runId));
            return true;
        }
        if (State.phase!=ExperimentPhase::Revisit || !State.revisitStartedAt ||
            Host->LockedRescueMethod(D,State.runId)!=Branch) return Fail(TEXT("Unexpected revisit branch"));
        if (!Save->AllowsGameplay() || !PC->HasGameplayControl())
        {
            Walk(false);
            NeutralFrames=2;
            return false;
        }
        // The physical axis must return to neutral after a save or phase
        // change. Keep it released through a complete input sampling frame.
        if (NeutralFrames>0) { --NeutralFrames; return false; }
        const auto* Scene=D->GetRevisitLayout()->CapturePreparedLayout();
        if (!Scene || !D->GetNarrative()) return Fail(TEXT("Missing town layout"));
        const bool bCrowd=!State.crowdContentDelivered;
        const auto Slot=bCrowd ? RevisitSlot::Crowd : RevisitSlot::Teacher;
        auto* Actor=bCrowd ? Scene->CrowdActor.Get() : Scene->TeacherActor.Get();
        if (!Actor || (!bCrowd && !bSawCrowd)) return Fail(TEXT("Missing speaker or early delivery"));
        const auto Delta=Actor->GetActorLocation()-Pawn->GetActorLocation();
        PC->SetControlRotation(FVector::VectorPlaneProject(Delta,Pawn->GetActorUpVector()).Rotation());
        const auto* Active=D->GetNarrative()->CurrentSegment();
        Walk(Delta.Size()>260. && !Active);
        if (!Active) return false;
        const auto& Frame=D->GetWorldAudio()->GetCommittedFrame();
        if (!Frame.bAudible || Frame.World!=FWorldAudioBinding{State.runId,2,State.recoveryGeneration} ||
            !Frame.Loops.ContainsByPredicate([](const FWorldAudioLoop& Loop){
                return Loop.Source.Domain==EWorldAudioDomain::World && Loop.Cue==WorldAudioCueId(EWorldAudioCue::TownBed);
            }) || Frame.Loops.ContainsByPredicate([](const FWorldAudioLoop& Loop){
                return Loop.Cue==WorldAudioCueId(EWorldAudioCue::ForestBed);
            })) return Fail(TEXT("Revealed dialogue must use the current town bed without rescue ambience"));
        const auto Line=RevisitRules::Describe(Branch,Slot);
        const auto& Media=Active->media;
        if (Slot!=Active->slot || !Line || !Media.keyContent || Media.key.segmentId!=Line->segment ||
            Media.keyContent!=Line->keyContent || Media.mode!=media::DeliveryMode::TextOnlyChosen ||
            Media.key.runId!=State.runId || Media.key.recoveryGeneration!=State.recoveryGeneration)
            return Fail(TEXT("Speaker, delivery mode or conversation key changed unexpectedly"));
        if (bCrowd)
        {
            FirstPlayback=Media.key.playbackGeneration;
            bSawCrowd=true;
        }
        else
        {
            if (Media.key.playbackGeneration<=FirstPlayback) return Fail(TEXT("Teacher reused the crowd receipt"));
            bSawTeacher=true;
        }
        return false;
    }
};

bool QueueTownCompletion(FAutomationTestBase& Test,AExperimentWorldDirector& Director,RescueMethod Method)
{
    auto Queue=Method==RescueMethod::Magic ? QueueMagicRescueVictory :
        Method==RescueMethod::Sword ? QueueSwordRescueVictory : QueueMixedRescueVictory;
    if (!Queue(Test,Director)) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FWalkTown(Test,Director,Method));
    return true;
}

bool PlayThrough(FAutomationTestBase& Test,RescueMethod Method)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || !World->IsGameWorld()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            return QueueTownCompletion(Test,**It,Method);
        }
    }
    Test.AddError(TEXT("Expected the normal game world"));
    return false;
}
}

bool QueueMagicTownCompletion(FAutomationTestBase& Test,AExperimentWorldDirector& Director)
{
    return QueueTownCompletion(Test,Director,experiment::RescueMethod::Magic);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevisitMagicEnd,"UEgame.B10.World.EndToEndMagic",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevisitSwordEnd,"UEgame.B10.World.EndToEndSword",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevisitMixedEnd,"UEgame.B10.World.EndToEndMixed",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

bool FRevisitMagicEnd::RunTest(const FString&) { return PlayThrough(*this,experiment::RescueMethod::Magic); }
bool FRevisitSwordEnd::RunTest(const FString&) { return PlayThrough(*this,experiment::RescueMethod::Sword); }
bool FRevisitMixedEnd::RunTest(const FString&) { return PlayThrough(*this,experiment::RescueMethod::Mixed); }
#endif
