#pragma once
#include "Components/ActorComponent.h"
#include "Audio/LocalAudioSettings.h"
#include "Contracts/VoiceNotice.h"
#include "ExperimentAudioWorldComponent.generated.h"

class UAudioComponent;
class USceneComponent;
class UExperimentAudioConfig;
struct FAudioCueBinding;

struct FWorldAudioBinding
{
    uint64 Run{}, Epoch{}, RecoveryGeneration{};
    bool operator==(const FWorldAudioBinding&) const = default;
};

struct FWorldAudioSource
{
    uint64 Entity{}, BindingRevision{};
    TWeakObjectPtr<USceneComponent> Anchor;
};

struct FWorldAudioEvent
{
    FWorldAudioSource Source;
    uint64 Serial{};
    FName Cue;
    FVector Position = FVector::ZeroVector;
};

struct FWorldAudioLoop
{
    FWorldAudioSource Source;
    FName Slot, Cue;
    float Intensity = 1.f;
};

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
        uint64 Revision{}, LastSerial{};
        TWeakObjectPtr<USceneComponent> Anchor;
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
    TMap<uint64,FSourceState> Sources;
    TArray<FLoopInstance> Loops;
    std::optional<FVoiceDuckLease> Duck;
    uint64 LeaseSerial = 0;
    uint64 BindingSerial = 0;
    bool bPushedLevels = false, bFrozen = false;
    UAudioComponent* Play(const FAudioCueBinding& Cue, USceneComponent* Anchor, FVector Location, float Intensity);
    void Stop(UAudioComponent* Component);
    void StopWorldSounds();
};
