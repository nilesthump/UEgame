#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Revisit/TownSpeakerTrace.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Audio/RevisitVoiceComponent.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "Revisit/RevisitConfig.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "InputKeyEventArgs.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UObjectIterator.h"

bool QueueMagicRescueVictory(FAutomationTestBase&,AExperimentWorldDirector&);
bool QueueSwordRescueVictory(FAutomationTestBase&,AExperimentWorldDirector&);
bool QueueMixedRescueVictory(FAutomationTestBase&,AExperimentWorldDirector&);

namespace
{
using namespace experiment;

// Observe the normal Director callback and Session credits. Never drain the
// presentation/voice queues or submit delivery receipts from this test.
class FMagicFallback
{
    using Slot=RevisitSlot;
    using Mode=media::DeliveryMode;
    enum class Action { LoseVoice, Mute, Unmute, Finish };
    struct FStep { Slot Speaker; Mode Delivery; Action Next; };
    static constexpr FStep Steps[]={
        {Slot::Crowd,Mode::VoiceAndText,Action::LoseVoice},
        {Slot::Crowd,Mode::TextFallback,Action::Mute},
        {Slot::Crowd,Mode::TextOnlyChosen,Action::Unmute},
        {Slot::Crowd,Mode::VoiceAndText,Action::LoseVoice},
        {Slot::Crowd,Mode::TextFallback,Action::Finish},
        {Slot::Teacher,Mode::VoiceAndText,Action::LoseVoice},
        {Slot::Teacher,Mode::TextFallback,Action::Finish}
    };
    static constexpr int32 Count=UE_ARRAY_COUNT(Steps);
    int32 Index{};
    bool bStarted{};
    media::RevisitPlaybackKey Previous;
    std::optional<media::VoiceInstanceKey> Attempt;
    double FirstPaint{},Minimum{};
    float OriginalVoice{};
    uint64 MutedRevision{};
    TWeakObjectPtr<UExperimentSubsystem> Owner;
    TWeakObjectPtr<ULocalPlayer> Player;

    void Advance() { ++Index; bStarted=false; FirstPaint=0.; }

public:
    ~FMagicFallback()
    {
        // A failed test must not leave the temporary mute behind.
        if (!MutedRevision || !Owner.IsValid() || !Player.IsValid()) return;
        auto Levels=Owner->GetAudioSettings();
        if (Levels.Revision!=MutedRevision) return;
        Levels.Voice=OriginalVoice;
        Owner->ApplyAudioSettingsIntent(Player.Get(),Levels);
    }

    bool CheckDelivery(FAutomationTestBase& Test,const ExperimentViewProjection& State,double Now)
    {
        if (State.teacherRecallDelivered && !State.crowdContentDelivered) return false;
        if (Index<Count)
        {
            const auto Step=Steps[Index];
            const bool Delivered=Step.Speaker==Slot::Crowd ? State.crowdContentDelivered : State.teacherRecallDelivered;
            if (Delivered)
            {
                if (Step.Next!=Action::Finish || !bStarted || !FirstPaint || Now-FirstPaint<Minimum) return false;
                Test.AddInfo(FString::Printf(TEXT("Fallback %llu delivered after %.4fs, minimum %.4fs"),
                    uint64(Previous.playbackGeneration),Now-FirstPaint,Minimum));
                Advance();
            }
        }
        return State.phase!=ExperimentPhase::Ended || Index==Count;
    }

    const TCHAR* Observe(FAutomationTestBase& Test,AExperimentWorldDirector& D,AExperimentPlayerController& PC,
        UExperimentSubsystem& Host,const RevisitSegment& Active)
    {
        if (Index>=Count) return TEXT("Unexpected dialogue after both deliveries");
        const auto& Job=Active.media;
        const auto Step=Steps[Index];
        const auto* Content=D.GetRevisitContent();
        const auto* Line=Content ? Content->Resolve(RescueMethod::Magic,Active.slot) : nullptr;
        auto* UI=D.GetPresentation();
        auto* Voice=D.GetVoiceComponent();
        if (!Line || !UI->HasSegment() || !Voice || Job.key.environmentEpoch!=2 ||
            Job.key.contentRevision!=Line->Revision || Job.minimumReadSeconds!=Line->MinimumSeconds ||
            !FMath::IsFinite(Job.minimumReadSeconds) || Job.minimumReadSeconds<=0.)
            return TEXT("Missing presentation or incorrect text revision and read window");
        if (!bStarted)
        {
            if (Previous==Job.key) return nullptr; // A settings intent takes effect on the next narrative tick.
            if (Job.key.playbackGeneration<=Previous.playbackGeneration || Active.slot!=Step.Speaker ||
                Job.mode!=Step.Delivery || Host.GetAudioSettings().IsVoiceMuted()!=(Job.mode==Mode::TextOnlyChosen))
                return TEXT("Unexpected fallback, mute state or playback generation");
            if (Index && Steps[Index-1].Speaker==Step.Speaker)
            {
                auto Expected=Previous;
                Expected.playbackGeneration=Job.key.playbackGeneration;
                if (Job.key!=Expected) return TEXT("Replay changed more than its playback generation");
            }
            Previous=Job.key;
            Minimum=Job.minimumReadSeconds;
            bStarted=true;
            Test.AddInfo(FString::Printf(TEXT("Magic run %llu segment %s generation %llu mode %d"),
                uint64(Job.key.runId),*Line->Id,uint64(Job.key.playbackGeneration),int32(Job.mode)));
            if (Step.Next==Action::LoseVoice)
            {
                if (!Job.voice || Job.voice->playback!=Job.key || !Voice->OwnsVoiceInstance(*Job.voice))
                    return TEXT("No attributable voice attempt before fallback");
                Attempt=Job.voice;
                // Missing bindings already produce a fault. If audio is installed later,
                // revoke only this prepared instance, without changing shared assets.
                if (Attempt->audioRevision) Voice->CancelVoice(*Attempt);
                Advance();
                return nullptr;
            }
        }
        if (Previous!=Job.key || Job.mode!=Step.Delivery || Job.voice || Job.minimumVoiceSeconds!=0. ||
            (Attempt && Voice->OwnsVoiceInstance(*Attempt))) return TEXT("Text replay retained a voice or changed identity");
        const double Now=UI->MediaSeconds();
        if (!FirstPaint)
        {
            for (TObjectIterator<URevisitDialogueWidget> It;It;++It)
                if (It->GetOwningPlayer()==&PC && It->IsInViewport() && It->HasPainted())
                {
                    FirstPaint=Now-(FPlatformTime::Seconds()-It->GetFrame().DrawnAt);
                    break;
                }
        }
        if (Step.Next==Action::Finish || !FirstPaint || Now-FirstPaint<Minimum*0.15) return nullptr;
        if (Now-FirstPaint>=Minimum) return TEXT("Missed the interruption before the read deadline");
        auto Levels=Host.GetAudioSettings();
        const bool bMute=Step.Next==Action::Mute;
        if (bMute)
        {
            Owner=&Host;
            Player=PC.GetLocalPlayer();
            OriginalVoice=Levels.Voice;
        }
        Levels.Voice=bMute ? 0.f : OriginalVoice;
        if (!Host.ApplyAudioSettingsIntent(PC.GetLocalPlayer(),Levels) || Host.GetAudioSettings().IsVoiceMuted()!=bMute)
            return TEXT("Project voice setting change rejected");
        MutedRevision=bMute ? Host.GetAudioSettings().Revision : 0;
        Advance();
        return nullptr;
    }
};

// Run in a fresh normal-map process. The camera may be steered by the test,
// but only viewport movement can put the player in either speaker's range.
class FWalkTown final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    RescueMethod Branch;
    TUniquePtr<FMagicFallback> Fallback;
    double Deadline{};
    bool bWalking{},bSawCrowd{},bSawTeacher{};
    uint64 FirstPlayback{};
    DeliveryRecord Crowd{},Teacher{};
    RevisitTest::FTownSpeakerTrace CrowdTrace,TeacherTrace;
    bool bCrowdDelivered{},bTeacherDelivered{};

    void ReportTown() const
    {
        CrowdTrace.Report(Test,TEXT("crowd"),bSawCrowd,bCrowdDelivered);
        TeacherTrace.Report(Test,TEXT("teacher"),bSawTeacher,bTeacherDelivered);
    }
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
        ReportTown();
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
        // Only the last, fully delivered attempt for each speaker may enter the result.
        const auto Matches=[&](const TCHAR* Field,const DeliveryRecord& Observed)
        {
            const TSharedPtr<FJsonObject>* Delivery=nullptr;
            if (!Observed.IsValid() || !Record->TryGetObjectField(Field,Delivery) || !Delivery || !Delivery->IsValid())
                return false;
            using Mode=media::DeliveryMode;
            return Observed.mode==(Fallback ? Mode::TextFallback : Mode::TextOnlyChosen) &&
                (*Delivery)->GetStringField(TEXT("DeliveryMode"))==(Fallback ? TEXT("TextFallback") : TEXT("TextOnlyChosen")) &&
                (*Delivery)->GetStringField(TEXT("AudioHealth"))==(Fallback ? TEXT("Fault") : TEXT("NotRequested")) &&
                (*Delivery)->GetStringField(TEXT("MediaPolicyVersion"))==LexToString(Observed.policyRevision) &&
                (*Delivery)->GetStringField(TEXT("PlaybackGeneration"))==LexToString(Observed.playbackGeneration) &&
                (*Delivery)->GetStringField(TEXT("RecoveryGeneration"))==LexToString(Observed.recoveryGeneration);
        };
        FGuid Commit,Result;
        return Record->GetNumberField(TEXT("SchemaVersion"))==4 &&
            Matches(TEXT("CrowdDelivery"),Crowd) && Matches(TEXT("TeacherDelivery"),Teacher) &&
            Record->GetStringField(TEXT("RunId"))==Id &&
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
    FWalkTown(FAutomationTestBase& In,AExperimentWorldDirector& D,RescueMethod Method,bool bFallback)
        :Test(In),Director(&D),Branch(Method)
    {
        if (bFallback) Fallback=MakeUnique<FMagicFallback>();
    }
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
        bCrowdDelivered=State.crowdContentDelivered;
        bTeacherDelivered=State.teacherRecallDelivered;
        const auto Stage=Save->GetState();
        const auto Now=FPlatformTime::Seconds();
        if (!Deadline)
        {
            Deadline=Now+70.;
            RevisitTest::RestoreLocalWindow(*D->GetWorld());
            if (!Fallback)
            {
                // Select the supported text-only mode via the normal settings intent.
                auto Audio=Host->GetAudioSettings();
                Audio.Voice=0.f;
                if (!Host->ApplyAudioSettingsIntent(PC->GetLocalPlayer(),Audio)) return Fail(TEXT("Mute rejected"));
            }
            else if (Host->GetAudioSettings().IsVoiceMuted()) return Fail(TEXT("Expected an unmuted fresh game"));
        }
        if (State.phase==ExperimentPhase::Revisit && !bTeacherDelivered)
            (bCrowdDelivered ? TeacherTrace : CrowdTrace).Observe(*D,*PC,
                bCrowdDelivered ? RevisitSlot::Teacher : RevisitSlot::Crowd,
                Save->AllowsGameplay() && PC->HasGameplayControl());
        if (Now>Deadline || Stage==EExperimentRecoveryState::RecoveryPaused || Stage==EExperimentRecoveryState::ExportPaused)
            return Fail(FString::Printf(TEXT("Town phase=%d storage=%d position=%s seenCrowd=%d seenTeacher=%d %s"),
                int32(State.phase),int32(Stage),*Pawn->GetActorLocation().ToCompactString(),
                bSawCrowd,bSawTeacher,*Save->GetLastDiagnostic()));
        if (Fallback && (!D->GetPresentation() || !Fallback->CheckDelivery(Test,State,D->GetPresentation()->MediaSeconds())))
            return Fail(TEXT("Session credited a cancelled job or a fallback before its own complete read"));
        if (State.phase==ExperimentPhase::Ended)
        {
            Walk(false);
            if (!State.revisitCompletedAt || !State.crowdContentDelivered || !State.teacherRecallDelivered ||
                !bSawCrowd || !bSawTeacher) return Fail(TEXT("Premature end without both visible conversations"));
            if (Stage!=EExperimentRecoveryState::Terminal) return false;
            ReportTown();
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
        if (NeutralFrames>0)
        {
            --NeutralFrames;
            if (!Fallback || !D->GetNarrative() || !D->GetNarrative()->CurrentSegment()) return false;
        }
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
            Media.keyContent!=Line->keyContent || (!Fallback && Media.mode!=media::DeliveryMode::TextOnlyChosen) ||
            Media.key.runId!=State.runId || Media.key.recoveryGeneration!=State.recoveryGeneration)
            return Fail(TEXT("Speaker, delivery mode or conversation key changed unexpectedly"));
        if (Fallback)
            if (const auto* Failure=Fallback->Observe(Test,*D,*PC,*Host,*Active)) return Fail(Failure);
        (bCrowd ? Crowd : Teacher)=DeliveryRecord{
            Media.mode,Media.policyRevision,Media.key.playbackGeneration,Media.key.recoveryGeneration};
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

bool QueueTownCompletion(FAutomationTestBase& Test,AExperimentWorldDirector& Director,RescueMethod Method,bool bFallback=false)
{
    auto Queue=Method==RescueMethod::Magic ? QueueMagicRescueVictory :
        Method==RescueMethod::Sword ? QueueSwordRescueVictory : QueueMixedRescueVictory;
    if (!Queue(Test,Director)) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FWalkTown(Test,Director,Method,bFallback));
    return true;
}

bool PlayThrough(FAutomationTestBase& Test,RescueMethod Method,bool bFallback=false)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || !World->IsGameWorld()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            return QueueTownCompletion(Test,**It,Method,bFallback);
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
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevisitMagicVoiceFallback,"UEgame.B10.World.MagicVoiceFallback",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

bool FRevisitMagicEnd::RunTest(const FString&) { return PlayThrough(*this,experiment::RescueMethod::Magic); }
bool FRevisitSwordEnd::RunTest(const FString&) { return PlayThrough(*this,experiment::RescueMethod::Sword); }
bool FRevisitMixedEnd::RunTest(const FString&) { return PlayThrough(*this,experiment::RescueMethod::Mixed); }
bool FRevisitMagicVoiceFallback::RunTest(const FString&) { return PlayThrough(*this,experiment::RescueMethod::Magic,true); }
#endif
