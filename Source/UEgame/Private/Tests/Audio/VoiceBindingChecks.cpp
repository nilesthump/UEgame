#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Audio/RevisitVoiceComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Sound/SoundWave.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoiceBindingChecks, "UEgame.B11.Audio.VoiceBinding",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVoiceBindingChecks::RunTest(const FString&)
{
    using namespace experiment::media;
    auto* GI = NewObject<UGameInstance>(GEngine);
    GI->InitializeStandalone();
    auto* World = GI->GetWorld();
    auto* Owner = World->SpawnActor<AExperimentWorldDirector>();
    auto* Host = GI->GetSubsystem<UExperimentSubsystem>();
    const auto Run = Host->BindWorld(Owner);
    auto* Voice = Owner->GetVoiceComponent();
    auto* Config = NewObject<UExperimentAudioConfig>();
    auto* Wave = NewObject<USoundWave>(Config);
    Wave->Duration = 1.25f;
    FVoiceAssetBinding Binding;
    Binding.SegmentId = TEXT("test-segment");
    Binding.TextDigest = TEXT("fixture");
    Binding.AudioTextValidationRevision = 1;
    Binding.ValidatedDuration = Wave->Duration;
    Binding.Wave = Wave;
    Config->Voices.Add(Binding);
    TestNotNull(TEXT("Verified duration and text revision resolve"), Config->ResolveVoice(Binding.SegmentId, 1, Binding.TextDigest));
    TestNull(TEXT("Stale text revision"), Config->ResolveVoice(Binding.SegmentId, 2, Binding.TextDigest));
    TestNull(TEXT("Stale text content"), Config->ResolveVoice(Binding.SegmentId, 1, TEXT("other")));
    Config->Voices.Add(Binding);
    TestNull(TEXT("Ambiguous asset"), Config->ResolveVoice(Binding.SegmentId, 1, Binding.TextDigest));
    Config->Voices.Pop();
    Wave->bLooping = true;
    TestNull(TEXT("Looping voice rejected"), Config->ResolveVoice(Binding.SegmentId, 1, Binding.TextDigest));

    RevisitPlaybackKey Playback{Run, 1, 0, 1, 1, 1, 1, "test-content", "test-segment", 1, 1};
    auto OtherEpoch = Playback;
    ++OtherEpoch.environmentEpoch;
    TestFalse(TEXT("Another epoch in the same run and recovery cannot prepare a voice"),
        Voice->PrepareVoice(OtherEpoch, *Config, Binding.TextDigest, 1).has_value());
    OtherEpoch.environmentEpoch = 0;
    TestFalse(TEXT("An unspecified epoch cannot prepare a voice"),
        Voice->PrepareVoice(OtherEpoch, *Config, Binding.TextDigest, 1).has_value());
    const auto Old = Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 1);
    TestTrue(TEXT("Bad asset yields an attributable fault instance"), Old.has_value());
    if (Old)
    {
        auto* Mix = Owner->GetWorldAudio();
        const auto ExpectOldRejected = [&](const TCHAR* What) {
            const auto Unexpected = Mix->AcquireVoiceDuck(*Old);
            TestFalse(What, Unexpected.has_value());
            if (Unexpected) Mix->ReleaseVoiceDuck(*Unexpected);
        };
        const auto Notices = Voice->CaptureVoiceStatus(*Old);
        TestTrue(TEXT("One fault bound to originating work"), Notices.Num() == 1 &&
            Notices[0].instance == *Old && Notices[0].kind == VoiceNoticeKind::Fault);
        TestTrue(TEXT("Draining twice gives no duplicate"), Voice->CaptureVoiceStatus(*Old).IsEmpty());
        ExpectOldRejected(TEXT("A faulted instance cannot duck its current world"));
        Voice->CancelVoice(*Old);
        ExpectOldRejected(TEXT("A cancelled instance cannot duck again within the same epoch"));
        ++Playback.playbackGeneration;
        const auto New = Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 2);
        TestTrue(TEXT("Replacement gets a fresh voice instance"), New && New->audioInstanceGeneration > Old->audioInstanceGeneration);
        Voice->CancelVoice(*Old);
        if (New)
        {
            ExpectOldRejected(TEXT("A replaced instance cannot duck the same world"));
            TestTrue(TEXT("Old cancellation leaves the new fault intact"), Voice->CaptureVoiceStatus(*New).Num() == 1);
            TestFalse(TEXT("Fault cannot be played"), Voice->StartPreparedVoice(*New));
            constexpr uint64 Freeze = 42;
            TestTrue(TEXT("Checkpoint closes admission for the exhausted fault"),
                Voice->FreezeForCheckpoint(Freeze) == experiment::checkpoint::StepResult::Done);
            Voice->CancelVoice(*New);
            Voice->ReleaseCheckpointFreeze(Freeze + 1);
            TestFalse(TEXT("Canceling a voice cannot release the checkpoint's admission barrier"),
                Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 2).has_value());
            Voice->ReleaseCheckpointFreeze(Freeze);
            TestTrue(TEXT("The matching freeze token admits new work"),
                Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 2).has_value());
        }
    }
    const experiment::SessionCaptureKey Cut{Run, 0, 1};
    const experiment::SessionRestoreKey Restore{Cut, 1, 1};
    const auto Value = Host->CaptureSession(Owner, Cut);
    TestTrue(TEXT("Fixture can capture a stable world"), Value.has_value());
    if (Value)
    {
        TestTrue(TEXT("Restore revokes the previous voice"), Host->InstallSessionRestore(Owner, *Value, Restore));
        TestFalse(TEXT("Old playback request stays stale"), Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 2).has_value());
        TestTrue(TEXT("New continuation activated"), Host->ActivateSessionRestore(Owner, Restore).accepted);
        Playback.recoveryGeneration = Restore.generation;
        TestTrue(TEXT("Previous active instance cannot block the new generation"),
            Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 3).has_value());
    }
    Host->UnbindWorld(Owner);
    TestFalse(TEXT("An unbound director cannot prepare audio"), Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 2).has_value());
    GI->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
