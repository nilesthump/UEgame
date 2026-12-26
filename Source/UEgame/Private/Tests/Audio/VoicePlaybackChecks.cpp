#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Audio/RevisitVoiceComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

// An installed editor sound exercises the real software callback. Narrative
// content, its import, and listening in the candidate package are tested elsewhere.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoicePlaybackChecks, "UEgame.B11.Audio.PauseAndFinish",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
void CheckNoVoiceDuck(FAutomationTestBase& Test, UExperimentAudioWorldComponent& Mix,
                      const experiment::media::VoiceInstanceKey& Key, const TCHAR* What)
{
    if (!Test.TestFalse(TEXT("No background duck remains held"), Mix.GetVoiceDuckForTest().has_value())) return;
    const auto Unexpected = Mix.AcquireVoiceDuck(Key);
    Test.TestFalse(What, Unexpected.has_value());
    if (Unexpected) Mix.ReleaseVoiceDuck(*Unexpected);
}

class FObserveTestVoice final : public IAutomationLatentCommand
{
public:
    FObserveTestVoice(FAutomationTestBase& InTest, URevisitVoiceComponent* InVoice,
                      experiment::media::VoiceInstanceKey InKey, double InDuration)
        : Test(InTest), Voice(InVoice), Key(MoveTemp(InKey)),
          Deadline(FPlatformTime::Seconds() + InDuration + 6.) {}
    ~FObserveTestVoice() { if (Voice.IsValid()) Voice->CancelVoice(Key); }
    bool Update() override
    {
        if (!Voice.IsValid() || FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(TEXT("Lost voice binding or timed out awaiting an actual finish"));
            return true;
        }
        auto* Director = Cast<AExperimentWorldDirector>(Voice->GetOwner());
        auto* Mix = Director ? Director->GetWorldAudio() : nullptr;
        if (!Test.TestNotNull(TEXT("Playback retains its world mix"), Mix)) return true;
        if (PausedAt > 0 && !bResumed)
        {
            if (!Voice->CaptureVoiceStatus(Key).IsEmpty())
            {
                Test.AddError(TEXT("Frozen instance admitted a notice"));
                return true;
            }
            if (FPlatformTime::Seconds() - PausedAt < 0.12) return false;
            constexpr uint64 CaptureToken = 37;
            if (!Test.TestTrue(TEXT("Checkpoint accepts an existing content pause"),
                    Voice->FreezeForCheckpoint(CaptureToken) == experiment::checkpoint::StepResult::Done) ||
                !Test.TestFalse(TEXT("Content cannot resume through a held checkpoint"),
                    Voice->ResumeOrFault(Key, 1))) return true;
            Voice->ReleaseCheckpointFreeze(CaptureToken);
            if (!Voice->ResumeOrFault(Key, 1))
            {
                Test.AddError(TEXT("Could not resume the paused instance"));
                return true;
            }
            const auto Resumed = Mix->GetVoiceDuckForTest();
            if (!Test.TestTrue(TEXT("Resume acquires a new duck for the same voice and world"),
                BeforePause && Resumed && Resumed->Voice == Key && Resumed->World == BeforePause->World &&
                Resumed->Serial > BeforePause->Serial)) return true;
            Mix->ReleaseVoiceDuck(*BeforePause);
            Test.TestTrue(TEXT("A late release cannot undo the resumed duck"), Mix->GetVoiceDuckForTest() == Resumed);
            bResumed = true;
        }
        for (const auto& Notice : Voice->CaptureVoiceStatus(Key))
        {
            if (Notice.instance != Key || Notice.serial <= LastSerial)
            {
                Test.AddError(TEXT("Notice lost its binding or order"));
                return true;
            }
            LastSerial = Notice.serial;
            if (Notice.kind == experiment::media::VoiceNoticeKind::Fault)
            {
                Test.AddError(FString(UTF8_TO_TCHAR(Notice.reason.c_str())));
                return true;
            }
            if (Notice.kind == experiment::media::VoiceNoticeKind::PlayingObserved)
            {
                BeforePause = Mix->GetVoiceDuckForTest();
                if (!Test.TestTrue(TEXT("Playing already holds the current duck and repeat acquisition is idempotent"),
                    BeforePause && BeforePause->Voice == Key && BeforePause->World == Mix->GetCheckpointBinding() &&
                    Mix->AcquireVoiceDuck(Key) == BeforePause)) return true;
                if (!Voice->RequestPause(Key, 1) || Voice->ResumeOrFault(Key, 2))
                {
                    Test.AddError(TEXT("Freeze must hold for its own token"));
                    return true;
                }
                CheckNoVoiceDuck(Test, *Mix, Key, TEXT("A paused voice cannot reacquire the background duck"));
                PausedAt = FPlatformTime::Seconds();
            }
            if (Notice.kind == experiment::media::VoiceNoticeKind::EndCandidate)
            {
                Test.TestTrue(TEXT("Actual finish follows a verified pause and resume"), bResumed);
                CheckNoVoiceDuck(Test, *Mix, Key, TEXT("A finished voice cannot reacquire the background duck"));
                return true;
            }
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<URevisitVoiceComponent> Voice;
    experiment::media::VoiceInstanceKey Key;
    std::optional<FVoiceDuckLease> BeforePause;
    double Deadline, PausedAt = 0.;
    uint64 LastSerial = 0;
    bool bResumed = false;
};

class FRevokePlayingVoice final : public IAutomationLatentCommand
{
public:
    FRevokePlayingVoice(FAutomationTestBase& InTest, AExperimentWorldDirector& InDirector,
        UExperimentAudioConfig& InFixture, UExperimentAudioConfig& InAuthored,
        experiment::media::VoiceInstanceKey InKey, FWorldAudioBinding InOriginal, FLocalAudioSettings InLevels)
        : Test(InTest), Director(&InDirector), Fixture(&InFixture), Authored(&InAuthored), Key(MoveTemp(InKey)),
          Original(InOriginal), Levels(InLevels), Started(FPlatformTime::Seconds()) {}

    ~FRevokePlayingVoice()
    {
        if (Director.IsValid()) Director->GetVoiceComponent()->CancelVoice(Key);
    }

    bool Update() override
    {
        if (!Director.IsValid()) { Test.AddError(TEXT("Lost the live audio director")); return true; }
        if (FPlatformTime::Seconds() - Started < 0.08) return false;
        const auto& Binding = Fixture->Voices[0];
        UAudioComponent* Playing = nullptr;
        for (TObjectIterator<UAudioComponent> It; It; ++It)
            if (It->GetWorld() == Director->GetWorld() && It->Sound == Binding.Wave && It->IsPlaying())
            {
                Playing = *It;
                break;
            }
        if (!Test.TestNotNull(TEXT("A live game audio component is actually playing the probe wave"), Playing)) return true;
        if (!Test.TestTrue(TEXT("The real playback component uses the project's voice class and concurrency budget"),
            Playing->SoundClassOverride == Authored->VoiceClass && Playing->ConcurrencySet.Contains(Authored->VoiceConcurrency))) return true;
        auto* Mix = Director->GetWorldAudio();
        auto Next = Mix->GetCheckpointBinding();
        ++Next.Epoch;
        if (!Test.TestTrue(TEXT("The running game bound a new audio epoch"), Mix->Bind(Next, Authored.Get(), Levels))) return true;
        if (!Test.TestTrue(TEXT("The epoch switch synchronously stopped the actual component without a voice poll"),
                !IsValid(Playing) || !Playing->IsPlaying())) return true;
        auto* Voice = Director->GetVoiceComponent();
        Test.TestTrue(TEXT("Queued callbacks cannot escape the revoked world"), Voice->CaptureVoiceStatus(Key).IsEmpty());
        Test.TestFalse(TEXT("A revoked instance cannot be paused"), Voice->RequestPause(Key, 1));
        Test.TestFalse(TEXT("A late bind cannot restore the earlier environment"), Mix->Bind(Original, Authored.Get(), Levels));
        Test.TestTrue(TEXT("Rejected binding leaves the actual new environment intact"), Mix->GetCheckpointBinding() == Next);
        auto Playback = Key.playback;
        Playback.environmentEpoch = Next.Epoch;
        ++Playback.playbackGeneration;
        const auto Current = Voice->PrepareVoice(Playback, *Fixture.Get(), Binding.TextDigest, 1);
        if (!Test.TestTrue(TEXT("Replacement voice started in the current world"), Current && Voice->StartPreparedVoice(*Current)))
        {
            if (Current) Voice->CancelVoice(*Current);
            return true;
        }
        Voice->CancelVoice(Key);
        ADD_LATENT_AUTOMATION_COMMAND(FObserveTestVoice(Test, Voice, *Current, Binding.ValidatedDuration));
        return true;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TStrongObjectPtr<UExperimentAudioConfig> Fixture, Authored;
    experiment::media::VoiceInstanceKey Key;
    FWorldAudioBinding Original;
    FLocalAudioSettings Levels;
    double Started;
};
}

bool FVoicePlaybackChecks::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    if (!World || !World->GetGameInstance()) return TestTrue(TEXT("Needs a running game world"), false);
    auto* Host = World->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
    const auto View = Host->View();
    if (!View.IsSet()) return TestTrue(TEXT("Needs a bound Session"), false);
    for (TActorIterator<AExperimentWorldDirector> It(World); It; ++It)
    {
        if (!Host->IsCurrentBinding(*It, View->runId)) continue;
        auto* Authored = LoadObject<UExperimentAudioConfig>(nullptr,
            TEXT("/Game/UEgame/Audio/Runtime/DA_ExperimentAudio.DA_ExperimentAudio"));
        if (!TestTrue(TEXT("Authored voice mixing and concurrency are available"),
            Authored && Authored->HasValidMix() && Authored->VoiceConcurrency)) return false;
        auto* Config = DuplicateObject<UExperimentAudioConfig>(Authored, GetTransientPackage());
        FVoiceAssetBinding Binding;
        Binding.SegmentId = TEXT("B11.EditorProbe");
        Binding.Wave = LoadObject<USoundWave>(nullptr, TEXT("/Engine/EditorSounds/Notifications/CompileSuccess.CompileSuccess"));
        if (!IsValid(Binding.Wave)) return TestTrue(TEXT("Installed test sound loaded"), false);
        Binding.ValidatedDuration = Binding.Wave->GetDuration();
        Binding.TextDigest = TEXT("test-sound");
        Binding.AudioTextValidationRevision = 1;
        Config->Voices.Reset();
        Config->Voices.Add(Binding);
        auto* Mix = It->GetWorldAudio();
        const auto Original = Mix->GetCheckpointBinding();
        if (!TestTrue(TEXT("Game has the authored audio binding"), Original.Run == View->runId && Original.Epoch))
            return false;
        experiment::media::RevisitPlaybackKey Playback{View->runId, Original.Epoch, View->recoveryGeneration,1,1,1,1,
            "B11.fixture","B11.EditorProbe",1,1};
        auto* Voice = It->GetVoiceComponent();
        const TArray<USoundConcurrency*> InvalidBudgets{nullptr, NewObject<USoundConcurrency>(Config)};
        for (auto* Budget : InvalidBudgets)
        {
            Config->VoiceConcurrency = Budget;
            const auto Fault = Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 1);
            if (!TestTrue(TEXT("Missing or foreign concurrency yields an attributable fault"), Fault.has_value())) return false;
            const auto Rejected = Voice->CaptureVoiceStatus(*Fault);
            TestTrue(TEXT("A valid wave with an unregistered voice budget never starts"),
                !Voice->StartPreparedVoice(*Fault) && Rejected.Num() == 1 &&
                Rejected[0].instance == *Fault && Rejected[0].kind == experiment::media::VoiceNoticeKind::Fault);
            Voice->CancelVoice(*Fault);
            ++Playback.playbackGeneration;
        }
        Config->VoiceConcurrency = Authored->VoiceConcurrency;
        const auto Cancelled = Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 1);
        if (!TestTrue(TEXT("Prepare a voice with the authored routing"), Cancelled.has_value())) return false;
        Voice->CancelVoice(*Cancelled);
        const auto Prepared = Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 1);
        if (!TestTrue(TEXT("Prepare an instance before the epoch changes"), Prepared.has_value())) return false;
        TestTrue(TEXT("Retrying the same playback replaces the audio instance"),
            Prepared->playback == Cancelled->playback && Prepared->audioInstanceGeneration > Cancelled->audioInstanceGeneration);
        CheckNoVoiceDuck(*this, *Mix, *Cancelled, TEXT("A cancelled instance cannot duck on its replacement's behalf"));
        CheckNoVoiceDuck(*this, *Mix, *Prepared, TEXT("Preparation alone must not duck the world"));
        auto Next = Original;
        ++Next.Epoch;
        const auto Levels = Host->GetAudioSettings();
        if (!TestTrue(TEXT("Change only the environment epoch"), Mix->Bind(Next, Authored, Levels)))
        {
            Voice->CancelVoice(*Prepared);
            return false;
        }
        TestFalse(TEXT("An earlier prepared instance cannot start in the new epoch"), Voice->StartPreparedVoice(*Prepared));
        TestFalse(TEXT("An earlier playback request cannot prepare again"),
            Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 1).has_value());
        Playback.environmentEpoch = Next.Epoch;
        ++Playback.playbackGeneration;
        const auto Key = Voice->PrepareVoice(Playback, *Config, Binding.TextDigest, 1);
        if (!Key || !Voice->StartPreparedVoice(*Key))
        {
            if (Key) Voice->CancelVoice(*Key);
            return TestTrue(TEXT("Real audio component started"), false);
        }
        ADD_LATENT_AUTOMATION_COMMAND(FRevokePlayingVoice(*this, **It, *Config, *Authored, *Key, Original, Levels));
        return true;
    }
    return TestTrue(TEXT("Needs the current world director"), false);
}
#endif
