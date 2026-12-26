#pragma once

#include "Components/ActorComponent.h"
#include "Contracts/VoiceNotice.h"
#include "Contracts/CheckpointParticipant.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "RevisitVoiceComponent.generated.h"

class UAudioComponent;
class UExperimentAudioConfig;
class UExperimentSubsystem;

UCLASS()
class URevisitVoiceComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    using FInstanceKey = experiment::media::VoiceInstanceKey;
    using FNotice = experiment::media::VoiceNotice;
    std::optional<FInstanceKey> PrepareVoice(const experiment::media::RevisitPlaybackKey& Playback,
        const UExperimentAudioConfig& Config, const FString& TextDigest, uint64 DeviceRevision);
    bool StartPreparedVoice(const FInstanceKey& Key);
    TArray<FNotice> CaptureVoiceStatus(const FInstanceKey& Key);
    bool OwnsVoiceInstance(const FInstanceKey& Key) const { return IsInGameThread() && Active == Key; }
    bool CanDuckWorldAudio(const FInstanceKey& Key) const;
    bool RequestPause(const FInstanceKey& Key, uint64 FreezeToken);
    bool ResumeOrFault(const FInstanceKey& Key, uint64 FreezeToken);
    void CancelVoice(const FInstanceKey& Key);
    void RevokeWorldVoice();
    void ResetForBinding();
    experiment::checkpoint::StepResult FreezeForCheckpoint(uint64 Token);
    void ReleaseCheckpointFreeze(uint64 Token);
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    enum class EVoiceState { Empty, Prepared, Starting, Playing, Paused, Ended, Fault };
    UPROPERTY() TObjectPtr<UAudioComponent> Audio;
    std::optional<FInstanceKey> Active;
    EVoiceState State = EVoiceState::Empty;
    TArray<FNotice> Notices;
    uint64 InstanceSerial = 0;
    uint64 NoticeSerial = 0;
    uint64 PauseToken = 0;
    uint64 CheckpointToken = 0;
    bool bPausedForCheckpoint = false;
    uint32 DeviceId = 0;
    double Started = 0., FirstPlaying = 0., PausedAt = 0., Duration = 0., StartTimeout = 0., EndGrace = 0.;
    bool bChangedWhilePaused = false;
    UExperimentSubsystem* FindCurrentHost(const experiment::media::RevisitPlaybackKey& Playback) const;
    UExperimentSubsystem* GetActiveHost(const FInstanceKey& Key);
    bool HasDevice() const;
    std::optional<FVoiceDuckLease> DuckLease;
    void UpdateDuck(bool bSpeaking);
    void Observe();
    void OnFinished(UAudioComponent* Sender, FInstanceKey Original);
    void Fail(const char* Reason);
    void Notify(experiment::media::VoiceNoticeKind Kind, const char* Reason = "");
};
