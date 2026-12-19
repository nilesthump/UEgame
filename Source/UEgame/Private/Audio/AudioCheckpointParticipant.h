#pragma once
#include "CoreMinimal.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Contracts/CheckpointParticipant.h"
#include "UObject/StrongObjectPtr.h"

class UExperimentAudioConfig;
class URevisitVoiceComponent;

// Playback handles, device clocks, local mix levels and delivered narrative
// facts remain with their respective owners.
struct FAudioCheckpointValue
{
    uint64 Epoch{}, ConfigRevision{};
    FString ConfigPath;
    static bool Encode(const FAudioCheckpointValue&,TArray<uint8>&);
    static std::optional<FAudioCheckpointValue> Decode(TConstArrayView<uint8>);
};

class FAudioCheckpointParticipant final : public experiment::checkpoint::CheckpointParticipant<FAudioCheckpointValue>
{
    using Barrier = experiment::checkpoint::CaptureBarrier;
    using Key = experiment::checkpoint::RestoreKey;
    using Manifest = experiment::checkpoint::CheckpointManifest;
    using Proof = experiment::checkpoint::FreezeProof;
    using Step = experiment::checkpoint::StepResult;
public:
    FAudioCheckpointParticipant(UExperimentAudioWorldComponent& InWorld,URevisitVoiceComponent& InVoice)
        : World(InWorld), Voice(InVoice) {}
    void BindForRun(UExperimentAudioConfig* Config);
    experiment::checkpoint::DomainVersion GetVersion() const;
    Step FreezeForCapture(const Barrier&,Proof&) override;
    std::optional<FAudioCheckpointValue> CaptureCheckpointValue(const Manifest&,const Proof&) const override;
    void ReleaseFreeze(const Barrier&) noexcept override;
    void AbandonFreeze(const Barrier&) noexcept;
    bool ValidateCheckpointValue(const FAudioCheckpointValue&,const Manifest&,const Key&) const override;
    Step CancelAndDrain(const Key&) override;
    Step RestoreCheckpointValue(const FAudioCheckpointValue&,const Manifest&,const Key&) override;
    Step RebuildBindings(const Key&) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const Key&) const override;
private:
    UExperimentAudioWorldComponent& World;
    URevisitVoiceComponent& Voice;
    // CancelAndDrain releases the old mixer binding. Keep its authored config
    // alive across game-thread pumps until the restored binding is installed.
    TStrongObjectPtr<UExperimentAudioConfig> Config;
    uint64 Run{}, Generation{}, ReadySerial{};
    std::optional<Barrier> Frozen;
    FWorldAudioBinding FrozenWorld{}, Installed{};
    std::optional<Key> Restore;
};
