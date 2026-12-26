#pragma once
#include "Components/ActorComponent.h"
#include "Audio/LocalAudioSettings.h"
#include "Audio/WorldAudioFrame.h"
#include "Contracts/VoiceNotice.h"
#include "ExperimentAudioWorldComponent.generated.h"

class UAudioComponent;
class USceneComponent;
class UExperimentAudioConfig;
struct FAudioCueBinding;

struct FVoiceDuckLease
{
    FWorldAudioBinding World;
    experiment::media::VoiceInstanceKey Voice;
    uint64 Serial{};
    bool operator==(const FVoiceDuckLease&) const = default;
};

UCLASS()
class UExperimentAudioWorldComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    bool Bind(FWorldAudioBinding World, UExperimentAudioConfig* Config, const FLocalAudioSettings& Levels);
    bool OwnsVoiceRouting(const UExperimentAudioConfig& Candidate) const;
    FWorldAudioBinding GetCheckpointBinding() const { return Current; }
    bool IsCheckpointMediaFrozen(FWorldAudioBinding World) const { return Current == World && bFrozen; }
    uint64 GetCheckpointBindingSerial() const { return BindingSerial; }
    bool RestoreCheckpointBinding(FWorldAudioBinding World, UExperimentAudioConfig* InConfig);
    void ResetForBinding();
    void ApplyLocalLevels(const FLocalAudioSettings& Levels);
    bool CommitFrame(const FWorldAudioFrame& Frame);
    // Accepted intentions, independent of device, wave availability and voice budget.
    const FWorldAudioFrame& GetCommittedFrame() const { return CommittedFrame; }
#if WITH_DEV_AUTOMATION_TESTS
    int32 GetSourceCountForTest() const { return Sources.Num(); }
    std::optional<FVoiceDuckLease> GetVoiceDuckForTest() const { return Duck; }
#endif
    bool RegisterSource(FWorldAudioBinding World, const FWorldAudioSource& Source);
    void ConsumeCommittedEvents(FWorldAudioBinding World, TConstArrayView<FWorldAudioEvent> Ordered, bool bAudible);
    void ReconcileLoops(FWorldAudioBinding World, TConstArrayView<FWorldAudioLoop> Desired);
    void RetireSource(FWorldAudioBinding World, const FWorldAudioSource& Source);
    void FreezeMedia(FWorldAudioBinding World);
    void ResumeMedia(FWorldAudioBinding World);
    std::optional<FVoiceDuckLease> AcquireVoiceDuck(const experiment::media::VoiceInstanceKey& Voice);
    void ReleaseVoiceDuck(const FVoiceDuckLease& Lease);
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    struct FSourceState
    {
        uint64 Revision{};
        TWeakObjectPtr<USceneComponent> Anchor;
        TMap<FName,uint64> LastSerial;
    };
    struct FLoopInstance
    {
        FWorldAudioLoop Loop;
        TWeakObjectPtr<UAudioComponent> Audio;
    };
    UPROPERTY() TObjectPtr<UExperimentAudioConfig> Config;
    UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Playing;
    FWorldAudioBinding Current;
    FWorldAudioBinding LastAccepted;
    TMap<FWorldAudioSourceId,FSourceState> Sources;
    FWorldAudioFrame CommittedFrame;
    uint64 FrameSerial = 0;
    uint64 RetiredProjectile = 0;
    TArray<FLoopInstance> Loops;
    std::optional<FVoiceDuckLease> Duck;
    uint64 LeaseSerial = 0;
    uint64 BindingSerial = 0;
    bool bPushedLevels = false, bFrozen = false;
    bool IsLiveSource(const FWorldAudioSource& Source) const;
    bool ConsumeEvent(const FWorldAudioEvent& Event, bool bAudible);
    UAudioComponent* Play(const FAudioCueBinding& Cue, USceneComponent* Anchor, FVector Location, float Intensity);
    void Stop(UAudioComponent* Component);
    void StopEffects();
    void StopWorldSounds();
};
