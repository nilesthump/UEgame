#include "Audio/RevisitVoiceComponent.h"
#include "Audio/ExperimentAudioConfig.h"
#include "AudioDeviceHandle.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundWave.h"

using namespace experiment::media;

namespace
{
void RetireVoiceAudio(URevisitVoiceComponent& Owner, TObjectPtr<UAudioComponent>& Audio)
{
    if (IsValid(Audio))
    {
        Audio->OnAudioFinishedNative.RemoveAll(&Owner);
        Audio->Stop();
        if (IsValid(Audio)) Audio->DestroyComponent();
    }
    Audio = nullptr;
}
}

UExperimentSubsystem* URevisitVoiceComponent::FindCurrentHost(const RevisitPlaybackKey& Playback) const
{
    auto* Director = Cast<AExperimentWorldDirector>(GetOwner());
    auto* WorldAudio = Director ? Director->GetWorldAudio() : nullptr;
    if (!WorldAudio || !Playback.environmentEpoch || WorldAudio->GetCheckpointBinding() !=
        FWorldAudioBinding{Playback.runId, Playback.environmentEpoch, Playback.recoveryGeneration}) return nullptr;
    auto* Instance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    auto* Host = Instance ? Instance->GetSubsystem<UExperimentSubsystem>() : nullptr;
    if (!Host || !Host->IsCurrentBinding(Director, Playback.runId)) return nullptr;
    const auto View = Host->View();
    return View && View->recoveryGeneration == Playback.recoveryGeneration ? Host : nullptr;
}

UExperimentSubsystem* URevisitVoiceComponent::GetActiveHost(const FInstanceKey& Key)
{
    if (Active != Key) return nullptr;
    auto* Host = FindCurrentHost(Key.playback);
    if (!Host) RevokeWorldVoice();
    return Host;
}

std::optional<VoiceInstanceKey> URevisitVoiceComponent::PrepareVoice(const RevisitPlaybackKey& Playback,
    const UExperimentAudioConfig& Config, const FString& Digest, uint64 DeviceRevision)
{
    if (CheckpointToken || (Active && GetActiveHost(*Active)) || !DeviceRevision ||
        !Playback.playbackGeneration || Playback.segmentId.empty() || Playback.contentId.empty()) return std::nullopt;
    auto* Host = FindCurrentHost(Playback);
    if (!Host || !Host->AllowsGameplay()) return std::nullopt;
    const auto* Binding = Config.ResolveVoice(FName(UTF8_TO_TCHAR(Playback.segmentId.c_str())), Playback.contentRevision, Digest);
    Active = VoiceInstanceKey{Playback, ++InstanceSerial, Binding ? uint64(Binding->AudioRevision) : 0, DeviceRevision};
    NoticeSerial = 0;
    State = EVoiceState::Prepared;
    if (!Binding || !FMath::IsFinite(Config.VoiceStartupTimeout) || Config.VoiceStartupTimeout <= 0.f ||
        !FMath::IsFinite(Config.VoiceEndGrace) || Config.VoiceEndGrace <= 0.f)
    {
        Fail("Invalid voice asset, text version or timing configuration");
        return Active;
    }
    const auto* Director = CastChecked<AExperimentWorldDirector>(GetOwner());
    if (!Director->GetWorldAudio()->OwnsVoiceRouting(Config))
    {
        Fail("Voice class, mix or concurrency routing is unavailable");
        return Active;
    }
    const auto Device = GetWorld()->GetAudioDevice();
    if (!Device.IsValid()) { Fail("Audio device unavailable"); return Active; }
    DeviceId = Device.GetDeviceID();
    Duration = Binding->ValidatedDuration;
    StartTimeout = Config.VoiceStartupTimeout;
    EndGrace = Config.VoiceEndGrace;
    Audio = UGameplayStatics::CreateSound2D(this, Binding->Wave, 1.f, 1.f, 0.f, Config.VoiceConcurrency, false, false);
    if (!Audio) { Fail("Audio component creation failed"); return Active; }
    Audio->bCanPlayMultipleInstances = false;
    Audio->bSuppressSubtitles = true;
    Audio->bStopWhenOwnerDestroyed = true;
    Audio->SoundClassOverride = Config.VoiceClass;
    Audio->OnAudioFinishedNative.AddUObject(this, &URevisitVoiceComponent::OnFinished, *Active);
    return Active;
}

bool URevisitVoiceComponent::HasDevice() const
{
    if (!IsValid(Audio) || !GetWorld()) return false;
    const auto Device = GetWorld()->GetAudioDevice();
    return Device.IsValid() && Device.GetDeviceID() == DeviceId && Audio->GetAudioDevice() == GetWorld()->GetAudioDeviceRaw();
}

bool URevisitVoiceComponent::CanDuckWorldAudio(const FInstanceKey& Key) const
{
    // Ownership outlives playback so presentation can still consume terminal notices.
    return OwnsVoiceInstance(Key) && State == EVoiceState::Playing && FindCurrentHost(Key.playback) &&
        HasDevice() && !Audio->IsVirtualized() && Audio->GetPlayState() == EAudioComponentPlayState::Playing;
}

void URevisitVoiceComponent::Notify(VoiceNoticeKind Kind, const char* Reason)
{
    // Each instance produces at most one playing notice and one terminal notice.
    Notices.Add(FNotice{*Active, ++NoticeSerial, FPlatformTime::Seconds(), Kind, Reason});
}

void URevisitVoiceComponent::Fail(const char* Reason)
{
    if (State == EVoiceState::Fault) return;
    State = EVoiceState::Fault;
    UpdateDuck(false);
    Notify(VoiceNoticeKind::Fault, Reason);
    if (IsValid(Audio)) Audio->Stop();
}

void URevisitVoiceComponent::UpdateDuck(bool bSpeaking)
{
    auto* Director = Cast<AExperimentWorldDirector>(GetOwner());
    auto* Mix = Director ? Director->GetWorldAudio() : nullptr;
    if (bSpeaking && Active && Mix)
        DuckLease = Mix->AcquireVoiceDuck(*Active);
    else if (DuckLease)
    {
        if (Mix) Mix->ReleaseVoiceDuck(*DuckLease);
        DuckLease.reset();
    }
}

bool URevisitVoiceComponent::StartPreparedVoice(const FInstanceKey& Key)
{
    auto* Host = GetActiveHost(Key);
    if (!Host || !Host->AllowsGameplay() || CheckpointToken || State != EVoiceState::Prepared) return false;
    if (!HasDevice()) { Fail("Playback device changed before start"); return false; }
    Started = FPlatformTime::Seconds();
    State = EVoiceState::Starting;
    Audio->Play();
    Observe();
    return State == EVoiceState::Playing || State == EVoiceState::Starting;
}

void URevisitVoiceComponent::Observe()
{
    if (State != EVoiceState::Starting && State != EVoiceState::Playing) return;
    if (!HasDevice() || Audio->IsVirtualized()) { Fail("Audio binding lost or virtualized"); return; }
    const double Now = FPlatformTime::Seconds();
    const auto PlayState = Audio->GetPlayState();
    if (State == EVoiceState::Starting)
    {
        if (Now - Started > StartTimeout) { Fail("Voice start timed out"); return; }
        if (PlayState == EAudioComponentPlayState::Playing)
        {
            State = EVoiceState::Playing;
            FirstPlaying = Now;
            UpdateDuck(true);
            Notify(VoiceNoticeKind::PlayingObserved);
        }
        return;
    }
    if (Now - FirstPlaying > Duration + EndGrace || PlayState != EAudioComponentPlayState::Playing)
        Fail("Playback lost or no verified finish within its window");
}

void URevisitVoiceComponent::OnFinished(UAudioComponent* Sender, FInstanceKey Original)
{
    if (Sender != Audio || !GetActiveHost(Original) || State == EVoiceState::Fault || State == EVoiceState::Ended) return;
    if (State == EVoiceState::Paused) { bChangedWhilePaused = true; return; }
    const double Elapsed = FPlatformTime::Seconds() - FirstPlaying;
    if (State != EVoiceState::Playing || !HasDevice() || Audio->IsVirtualized() ||
        Elapsed < Duration || Elapsed > Duration + EndGrace)
    {
        Fail("Voice ended outside the verified playback window");
        return;
    }
    State = EVoiceState::Ended;
    UpdateDuck(false);
    Notify(VoiceNoticeKind::EndCandidate);
}

TArray<VoiceNotice> URevisitVoiceComponent::CaptureVoiceStatus(const FInstanceKey& Key)
{
    if (!GetActiveHost(Key)) return {};
    // While paused, Observe emits nothing. Notices already queued before the
    // pause still belong to the presentation step that must drain them.
    Observe();
    return MoveTemp(Notices);
}

bool URevisitVoiceComponent::RequestPause(const FInstanceKey& Key, uint64 Token)
{
    if (!GetActiveHost(Key) || Token == 0) return false;
    if (State == EVoiceState::Paused) return PauseToken == Token;
    Observe();
    if (State != EVoiceState::Playing || !HasDevice()) return false;
    State = EVoiceState::Paused;
    UpdateDuck(false);
    PauseToken = Token;
    PausedAt = FPlatformTime::Seconds();
    bChangedWhilePaused = false;
    Audio->SetPaused(true);
    return true;
}

bool URevisitVoiceComponent::ResumeOrFault(const FInstanceKey& Key, uint64 Token)
{
    if (CheckpointToken || !GetActiveHost(Key) || State != EVoiceState::Paused || PauseToken != Token) return false;
    PauseToken = 0;
    if (bChangedWhilePaused || !HasDevice() || Audio->IsVirtualized() || Audio->GetPlayState() != EAudioComponentPlayState::Paused)
    {
        Fail("Paused voice could not be verified");
        return false;
    }
    FirstPlaying += FPlatformTime::Seconds() - PausedAt;
    State = EVoiceState::Playing;
    Audio->SetPaused(false);
    Observe();
    if (State == EVoiceState::Playing) UpdateDuck(true);
    return State == EVoiceState::Playing;
}

void URevisitVoiceComponent::CancelVoice(const FInstanceKey& Key)
{
    if (Active == Key) RevokeWorldVoice();
}

experiment::checkpoint::StepResult URevisitVoiceComponent::FreezeForCheckpoint(uint64 Token)
{
    using Step = experiment::checkpoint::StepResult;
    if (!Token || (CheckpointToken && Token != CheckpointToken)) return Step::Fault;
    CheckpointToken = Token;
    if (!Active || !GetActiveHost(*Active)) return Step::Done;
    Observe();
    if (!Notices.IsEmpty()) return Step::Deferred;
    if (State == EVoiceState::Paused)
    {
        if (!bChangedWhilePaused && HasDevice() && !Audio->IsVirtualized() &&
            Audio->GetPlayState() == EAudioComponentPlayState::Paused) return Step::Done;
        if (bPausedForCheckpoint && PauseToken == Token)
        {
            // Presentation has already sealed this pause. A new notice here
            // would wait forever for that frozen reader. Silence the instance
            // now and let ResumeOrFault report the loss once at release.
            bChangedWhilePaused = true;
            RetireVoiceAudio(*this, Audio);
            return Step::Done;
        }
        Fail("Paused voice lost its device or stopped during checkpoint");
        return Step::Deferred;
    }
    if (State == EVoiceState::Playing && RequestPause(*Active, Token))
    {
        bPausedForCheckpoint = true;
        return Step::Done;
    }
    if (State == EVoiceState::Prepared || State == EVoiceState::Starting || State == EVoiceState::Playing)
    {
        Fail("Checkpoint could not pause this voice instance");
        return Step::Deferred;
    }
    return Notices.IsEmpty() ? Step::Done : Step::Deferred;
}

void URevisitVoiceComponent::ReleaseCheckpointFreeze(uint64 Token)
{
    if (!Token || Token != CheckpointToken) return;
    CheckpointToken = 0;
    if (bPausedForCheckpoint && Active) ResumeOrFault(*Active, Token);
    bPausedForCheckpoint = false;
}

void URevisitVoiceComponent::ResetForBinding()
{
    RevokeWorldVoice();
    CheckpointToken = 0;
}

void URevisitVoiceComponent::RevokeWorldVoice()
{
    UpdateDuck(false);
    Active.reset();
    State = EVoiceState::Empty;
    Notices.Reset();
    PauseToken = 0;
    bPausedForCheckpoint = false;
    RetireVoiceAudio(*this, Audio);
}

void URevisitVoiceComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ResetForBinding();
    Super::EndPlay(Reason);
}
