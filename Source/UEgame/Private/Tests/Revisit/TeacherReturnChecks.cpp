#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Revisit/TownSpeakerTrace.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Revisit/RevisitConfig.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UObjectIterator.h"

bool QueueMagicRescueVictory(FAutomationTestBase&,AExperimentWorldDirector&);

namespace TeacherReturn
{
using namespace experiment;
using Slot=RevisitSlot;

// Observe the actual subtitle without consuming a paint or a media receipt.
bool Painted(AExperimentPlayerController& PC)
{
    for (TObjectIterator<URevisitDialogueWidget> It;It;++It)
        if (It->GetOwningPlayer()==&PC && It->IsInViewport() && It->HasPainted()) return true;
    return false;
}

bool Exported(uint64 Run)
{
    const FString Id=LexToString(Run);
    const FString File=FPaths::ProjectSavedDir()/TEXT("Experiment/001/Results")/(Id+TEXT(".jsonl"));
    TArray<FString> Lines;
    TSharedPtr<FJsonObject> Row;
    return FFileHelper::LoadFileToStringArray(Lines,*File) && Lines.Num()==1 &&
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Lines[0]),Row) && Row &&
        Row->GetStringField(TEXT("RunId"))==Id && Row->GetStringField(TEXT("Ending"))==TEXT("Normal") &&
        Row->GetStringField(TEXT("FinalBranch"))==TEXT("Magic") &&
        Row->GetStringField(TEXT("LockedTeacherBranch"))==TEXT("Magic") &&
        Row->GetBoolField(TEXT("TeacherRecallDelivered")) && Row->GetBoolField(TEXT("CrowdContentDelivered"));
}

class FWalk final : public IAutomationLatentCommand
{
    enum class EStep { Bypass, Meet, Leave, Wait, Return, Crowd };
    EStep Step=EStep::Bypass;
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    uint64 Run{},First{},Nudge{},Replay{},Crowd{};
    double Deadline{},TeacherMeters{},NudgeStartedAt{},ReplayStartedAt{},NudgeSeconds{},ReplaySeconds{};
    bool bWalking{},bNudgePainted{},bReplayPainted{},bCrowdPainted{};
    int32 Neutral{2};
    RevisitTest::FTownSpeakerTrace ReplayTrace;
    int32 SaveBlocked{},ControlBlocked{},LastStorage{-1};
    double LatestTime{};
    bool bDelivered{};

    void ReportReplay() const
    {
        ReplayTrace.Report(Test,TEXT("teacher replay"),bReplayPainted,bDelivered);
        Test.AddInfo(FString::Printf(TEXT("Replay storage=%d saveBlocked=%d controlBlocked=%d elapsed=%.4f minimum=%.4f"),
            LastStorage,SaveBlocked,ControlBlocked,Replay ? LatestTime-ReplayStartedAt : 0.,ReplaySeconds));
    }

    void Walk(bool bDown)
    {
        if (bWalking==bDown || !Director.IsValid()) return;
        auto* V=Director->GetWorld()->GetGameViewport();
        if (!V || !V->Viewport) return;
        V->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,bDown ? IE_Pressed : IE_Released,
            bDown ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,V->Viewport));
        bWalking=bDown;
    }

    bool Fail(const TCHAR* Reason)
    {
        Walk(false);
        ReportReplay();
        Test.AddError(FString::Printf(TEXT("TeacherReturn step=%d run=%llu distance=%.2fm jobs=%llu/%llu/%llu/%llu: %s"),
            int32(Step),Run,TeacherMeters,First,Nudge,Replay,Crowd,Reason));
        return true;
    }

public:
    FWalk(FAutomationTestBase& In,AExperimentWorldDirector& D) : Test(In),Director(&D) {}
    ~FWalk() { Walk(false); }

    bool Update() override
    {
        if (Test.HasAnyErrors()) return true;
        auto* D=Director.Get();
        auto* PC=D ? Cast<AExperimentPlayerController>(D->GetWorld()->GetFirstPlayerController()) : nullptr;
        auto* Pawn=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* Host=D ? D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>() : nullptr;
        auto* Save=Host ? Host->GetRecoveryCoordinator() : nullptr;
        if (!Save || !Pawn || !Host->View()) return Fail(TEXT("Lost player or persistence"));
        const auto State=Host->View().GetValue();
        const auto Storage=Save->GetState();
        if (!Run)
        {
            Run=State.runId;
            Deadline=FPlatformTime::Seconds()+85.;
            RevisitTest::RestoreLocalWindow(*D->GetWorld());
            auto Levels=Host->GetAudioSettings();
            Levels.Voice=0.f;
            if (!Host->ApplyAudioSettingsIntent(PC->GetLocalPlayer(),Levels)) return Fail(TEXT("Mute rejected"));
        }
        if (Step==EStep::Return)
        {
            LastStorage=int32(Storage);
            if (!Save->AllowsGameplay()) ++SaveBlocked;
            if (!PC->HasGameplayControl()) ++ControlBlocked;
            if (D->GetPresentation()) LatestTime=D->GetPresentation()->MediaSeconds();
            bDelivered=State.teacherRecallDelivered;
            ReplayTrace.Observe(*D,*PC,Slot::Teacher,Save->AllowsGameplay() && PC->HasGameplayControl());
        }
        if (!Host->IsCurrentBinding(D,Run) || State.runId!=Run || FPlatformTime::Seconds()>Deadline ||
            Storage==EExperimentRecoveryState::RecoveryPaused || Storage==EExperimentRecoveryState::ExportPaused)
            return Fail(TEXT("Lost run, storage failure or timeout"));
        if (State.phase==ExperimentPhase::Ended)
        {
            Walk(false);
            if (Step!=EStep::Crowd || !bCrowdPainted || !State.revisitCompletedAt ||
                !State.crowdContentDelivered || !State.teacherRecallDelivered) return Fail(TEXT("Early completion"));
            if (Storage!=EExperimentRecoveryState::Terminal) return false;
            if (!Exported(Run)) return Fail(TEXT("Missing or inconsistent terminal record"));
            ReportReplay();
            Test.AddInfo(FString::Printf(TEXT("Run %llu teacher %llu, nudge %llu, replay %llu, crowd %llu"),
                Run,First,Nudge,Replay,Crowd));
            return true;
        }
        if (State.phase!=ExperimentPhase::Revisit || !State.revisitStartedAt ||
            Host->LockedRescueMethod(D,Run)!=RescueMethod::Magic ||
            (State.teacherRecallDelivered && !bReplayPainted) || (State.crowdContentDelivered && !bCrowdPainted))
            return Fail(TEXT("Wrong branch or interruption credited as delivery"));
        if (!Save->AllowsGameplay() || !PC->HasGameplayControl())
        {
            Walk(false);
            Neutral=2;
            return false;
        }
        // Wait for input to settle after a save, but observe new media jobs immediately.
        const bool bNeutral=Neutral>0;
        if (bNeutral) --Neutral;

        const auto* Scene=D->GetRevisitLayout()->CapturePreparedLayout();
        const auto* Config=D->GetRevisitContent();
        FVector Anchor;
        if (!Scene || !Config || !Pawn->GetPlayerConfig() || !Scene->TeacherActor.IsValid() ||
            !Scene->CrowdActor.IsValid() || !Scene->TeacherActor->CaptureAnchor(Scene->Teacher,Anchor))
            return Fail(TEXT("Town bindings disappeared"));
        const auto Position=Pawn->GetActorLocation();
        const auto Up=Pawn->GetActorUpVector();
        TeacherMeters=FVector::Dist(Position+Up*Pawn->GetPlayerConfig()->EyeHeightCm,Anchor)/100.;
        const auto* Active=D->GetNarrative()->CurrentSegment();
        const double Now=D->GetPresentation()->MediaSeconds();
        const uint64 Job=Active ? Active->media.key.playbackGeneration : 0;
        if (Active)
        {
            const auto Line=RevisitRules::Describe(RescueMethod::Magic,Active->slot);
            const auto& Media=Active->media;
            if (!Job || !Line || Media.keyContent!=Line->keyContent || Media.key.segmentId!=Line->segment ||
                Media.key.runId!=Run || Media.key.recoveryGeneration!=State.recoveryGeneration ||
                Media.mode!=media::DeliveryMode::TextOnlyChosen || !FMath::IsFinite(Media.minimumReadSeconds) ||
                Media.minimumReadSeconds<=0. ||
                !D->GetPresentation()->HasSegment())
                return Fail(TEXT("Invalid conversation identity or delivery mode"));
        }

        // Follow the right side of the gate both ways so the crowd cannot
        // preempt the nudge. Steering never moves the pawn directly.
        const auto Lane=Scene->PlayerFeet.TransformPosition(FVector(600.,600.,0.));
        const auto Steer=[&](FVector Target,double Stop)
        {
            if (bNeutral) return false;
            const auto Delta=FVector::VectorPlaneProject(Target-Position,Up);
            PC->SetControlRotation(Delta.Rotation());
            Walk(Delta.Size()>Stop);
            return Delta.Size()<=Stop;
        };
        const auto Teacher=Scene->TeacherActor->GetActorLocation();
        switch (Step)
        {
        case EStep::Bypass:
            if (Active) return Fail(TEXT("Speaker reached on bypass"));
            if (Steer(Lane,90.)) Step=EStep::Meet;
            break;
        case EStep::Meet:
            if (!Active) { Steer(Teacher,240.); break; }
            Walk(false);
            if (Active->slot!=Slot::Teacher) return Fail(TEXT("Teacher was not first"));
            if (!Painted(*PC)) break;
            First=Job;
            Step=EStep::Leave;
            break;
        case EStep::Leave:
            if (Active && Active->slot==Slot::Nudge)
            {
                Walk(false);
                if (Job<=First || Active->media.keyContent || TeacherMeters<=Config->TeacherExitMeters ||
                    TeacherMeters>Config->NudgeExitMeters) return Fail(TEXT("Invalid nudge after exit"));
                Nudge=Job;
                NudgeStartedAt=Now;
                NudgeSeconds=Active->media.minimumReadSeconds;
                Step=EStep::Wait;
                break;
            }
            if (Active && Job!=First) return Fail(TEXT("Unexpected replacement during exit"));
            if (Steer(Lane,90.)) return Fail(TEXT("Left the teacher without a nearby nudge"));
            break;
        case EStep::Wait:
            if (Active)
            {
                if (Active->slot!=Slot::Nudge || Job!=Nudge) return Fail(TEXT("Repeated nudge or unsolicited replay"));
                if (!bNudgePainted) bNudgePainted=Painted(*PC);
                break;
            }
            if (!bNudgePainted || Now-NudgeStartedAt<NudgeSeconds ||
                TeacherMeters<=Config->TeacherExitMeters || TeacherMeters>Config->NudgeExitMeters)
                return Fail(TEXT("Nudge did not finish in the nearby zone"));
            Test.AddInfo(FString::Printf(TEXT("Nudge %llu elapsed %.4fs, minimum %.4fs"),
                Nudge,Now-NudgeStartedAt,NudgeSeconds));
            Step=EStep::Return;
            break;
        case EStep::Return:
            if (State.teacherRecallDelivered)
            {
                if (!Replay || Now-ReplayStartedAt<ReplaySeconds)
                    return Fail(TEXT("Interrupted teacher time carried into replay"));
                Test.AddInfo(FString::Printf(TEXT("Replay %llu elapsed %.4fs, minimum %.4fs"),
                    Replay,Now-ReplayStartedAt,ReplaySeconds));
                Step=EStep::Crowd;
                break;
            }
            if (!Active) { Steer(Teacher,240.); break; }
            Walk(false);
            if (Active->slot!=Slot::Teacher || Job<=Nudge || Job<Replay)
                return Fail(TEXT("Expected fresh teacher replay"));
            if (Replay!=Job)
            {
                Replay=Job;
                ReplayStartedAt=Now;
                ReplaySeconds=Active->media.minimumReadSeconds;
                bReplayPainted=false;
            }
            if (!bReplayPainted) bReplayPainted=Painted(*PC);
            break;
        case EStep::Crowd:
            if (!State.teacherRecallDelivered) return Fail(TEXT("Teacher credit lost"));
            if (!Active) { Steer(Scene->CrowdActor->GetActorLocation(),250.); break; }
            Walk(false);
            if (Active->slot!=Slot::Crowd || Job<=Replay) return Fail(TEXT("Expected crowd after teacher"));
            if (Crowd!=Job) { Crowd=Job; bCrowdPainted=false; }
            if (!bCrowdPainted) bCrowdPainted=Painted(*PC);
            break;
        }
        return false;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTeacherReturnCheck,"UEgame.B10.World.TeacherReturn",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

bool FTeacherReturnCheck::RunTest(const FString&)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || Context.WorldType!=EWorldType::Game || !World->GetGameViewport()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            if (!QueueMagicRescueVictory(*this,**It)) return false;
            ADD_LATENT_AUTOMATION_COMMAND(TeacherReturn::FWalk(*this,**It));
            return true;
        }
    }
    AddError(TEXT("Expected the normal game viewport"));
    return false;
}
#endif
