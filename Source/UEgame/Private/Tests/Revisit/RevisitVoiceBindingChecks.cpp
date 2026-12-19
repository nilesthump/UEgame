#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Tests/Revisit/RevisitTestPlayer.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Audio/RevisitVoiceComponent.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Revisit/RevisitConfig.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevisitVoiceBindingChecks,"UEgame.B10.World.VoiceBindingLoss",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
// The editor notification is an audio transport probe only. It never binds a
// narrative ID, supplies story content or dispatches a Session receipt.
class FCheckRevisitVoice final : public IAutomationLatentCommand
{
public:
    FCheckRevisitVoice(FAutomationTestBase& InTest, AExperimentWorldDirector& InDirector)
        : Test(InTest), Director(&InDirector) {}
    ~FCheckRevisitVoice()
    {
        if (Prepared && Director.IsValid()) Director->GetPresentation()->CancelSegment();
    }

    bool Update() override
    {
        using namespace experiment::media;
        if (!Director.IsValid() || FPlatformTime::Seconds() > Deadline) return Fail(TEXT("Timed out"));
        auto* D = Director.Get();
        auto* Host = D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* UI = D->GetPresentation();
        auto* Mix = D->GetWorldAudio();
        auto* Voice = D->GetVoiceComponent();
        if (!Host || !Host->AllowsGameplay() || !UI->CaptureViewportGeneration()) return false;
        if (!Fixture.IsValid())
        {
            Authored.Reset(LoadObject<UExperimentAudioConfig>(nullptr,
                TEXT("/Game/UEgame/Audio/Runtime/DA_ExperimentAudio.DA_ExperimentAudio")));
            if (!Authored.IsValid()) return Fail(TEXT("Missing actual wave routing"));
            Fixture.Reset(DuplicateObject<UExperimentAudioConfig>(Authored.Get(),GetTransientPackage()));
            FVoiceAssetBinding Binding;
            Binding.SegmentId = TEXT("B10.TransportProbe");
            Binding.TextDigest = TEXT("non-narrative-test-probe");
            Binding.AudioTextValidationRevision = 1;
            Binding.Wave = LoadObject<USoundWave>(nullptr,TEXT("/Engine/EditorSounds/Notifications/CompileSuccess.CompileSuccess"));
            if (!Binding.Wave) return Fail(TEXT("Missing editor probe"));
            Binding.ValidatedDuration = Binding.Wave->GetDuration();
            Fixture->Voices.Add(Binding);
            Line = {Binding.SegmentId.ToString(),TEXT("test.transport"),TEXT("B10"),TEXT("final"),Binding.TextDigest,
                FText::AsCultureInvariant(TEXT("Audio transport probe")),1,Binding.ValidatedDuration+2.};
        }
        if (!Prepared)
        {
            const auto W = Mix->GetCheckpointBinding();
            Job = {{W.Run,W.Epoch,W.RecoveryGeneration,41,1,1,UI->CaptureViewportGeneration(),
                "test.transport","B10.TransportProbe",1,uint64(Case+1)},{},DeliveryMode::VoiceAndText,1,
                Line.MinimumSeconds,{},0.};
            if (!UI->PresentSegment(Job,Line,Fixture.Get()) || !Job.voice || !Voice->OwnsVoiceInstance(*Job.voice))
                return Fail(TEXT("Voice was not prepared"));
            Prepared = true;
            Revoked = false;
            return false;
        }
        const auto Sample = UI->CapturePresentationSample();
        if (!Sample) return false;
        if (!Sample->Voice || !Sample->Text.fullTextReadable) return Fail(TEXT("Missing active evidence"));
        const auto& Sound = *Sample->Voice;
        const auto Outcome = EvaluatePresentation(Job,Sample->Text,Sample->Voice).outcome;
        if (!Revoked)
        {
            if (Sound.fault) return Fail(TEXT("Playback fault before revocation"));
            if (!Sound.firstPlayingAt || (Case == 2 && !Sound.endedAt)) return false;
            if (Outcome != PresentationOutcome::Pending || (Case != 2 && Sound.endedAt))
                return Fail(TEXT("Unexpected early completion"));
            const auto World = Mix->GetCheckpointBinding();
            const uint64 Serial = Mix->GetCheckpointBindingSerial();
            if (!Case)
            {
                if (!Mix->Bind(World,Fixture.Get(),Host->GetAudioSettings()) || Mix->GetCheckpointBindingSerial()==Serial)
                    return Fail(TEXT("Same world did not replace the mix"));
            }
            else Voice->RevokeWorldVoice();
            if (Voice->OwnsVoiceInstance(*Job.voice) || !Voice->CaptureVoiceStatus(*Job.voice).IsEmpty())
                return Fail(TEXT("Revoked voice retained its identity"));
            Revoked = true;
            return false;
        }
        if (Case == 2)
        {
            if (Outcome == PresentationOutcome::Pending) return false;
            if (Outcome != PresentationOutcome::Complete || !Sound.endedAt || Sound.fault)
                return Fail(TEXT("Already verified finish did not survive the remaining read interval"));
            UI->CancelSegment();
            return true;
        }
        if (Outcome != PresentationOutcome::AudioFault) return Fail(TEXT("Missing voice remained pending"));
        UI->CancelSegment();
        if (!Case && !Mix->Bind(Mix->GetCheckpointBinding(),Authored.Get(),Host->GetAudioSettings()))
            return Fail(TEXT("Could not restore authored routing"));
        ++Case;
        Prepared = false;
        return false;
    }

private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TStrongObjectPtr<UExperimentAudioConfig> Authored, Fixture;
    FRevisitLine Line;
    experiment::media::MediaJob Job;
    double Deadline = FPlatformTime::Seconds()+24.;
    int32 Case{};
    bool Prepared{}, Revoked{};
    bool Fail(const TCHAR* Message)
    {
        Test.AddError(FString::Printf(TEXT("B10 audio transport case=%d: %s"),Case,Message));
        return true;
    }
};
}

bool FRevisitVoiceBindingChecks::RunTest(const FString&)
{
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (!World || Context.WorldType != EWorldType::Game) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World); It; ++It)
        {
            RevisitTest::RestoreLocalWindow(*World);
            ADD_LATENT_AUTOMATION_COMMAND(FCheckRevisitVoice(*this,**It));
            return true;
        }
    }
    AddError(TEXT("Missing audio host"));
    return false;
}
#endif
