#pragma once
#include "Contracts/CheckpointParticipant.h"
#include "Environment/EnvironmentTypes.h"

class UEnvironmentWorldComponent;
struct FCheckpointEnvelope;
struct FCheckpointWorldInventory;
struct FEnvironmentCheckpointValue
{
    uint64 ConfigRevision{},SpatialRevision{};
    FVector Center{};
    double RadiusCm{};
    FEnvironmentRuntime Runtime;
    std::optional<experiment::EnvironmentOutcome> Outcome;
    uint64 Capture{};
    double LogicalSeconds{};
    static bool Encode(const FEnvironmentCheckpointValue&,TArray<uint8>& Out);
    static std::optional<FEnvironmentCheckpointValue> Decode(TConstArrayView<uint8> Bytes);
};

class FEnvironmentCheckpointParticipant final :
    public experiment::checkpoint::CheckpointParticipant<FEnvironmentCheckpointValue>
{
    using FBarrier=experiment::checkpoint::CaptureBarrier;
    using FManifest=experiment::checkpoint::CheckpointManifest;
    using FProof=experiment::checkpoint::FreezeProof;
    using FStep=experiment::checkpoint::StepResult;
    using FRestore=experiment::checkpoint::RestoreKey;
public:
    explicit FEnvironmentCheckpointParticipant(UEnvironmentWorldComponent& In) : World(In) {}
    experiment::checkpoint::DomainVersion GetVersion() const;
    bool AppendInventory(experiment::ExperimentPhase Phase,const FCheckpointEnvelope* Saved,
                         FCheckpointWorldInventory& Out) const;
    FStep FreezeForCapture(const FBarrier&,FProof&) override;
    std::optional<FEnvironmentCheckpointValue> CaptureCheckpointValue(const FManifest&,const FProof&) const override;
    void ReleaseFreeze(const FBarrier&) noexcept override;
    bool ValidateCheckpointValue(const FEnvironmentCheckpointValue&,const FManifest&,const FRestore&) const override;
    FStep CancelAndDrain(const FRestore&) override;
    FStep RestoreCheckpointValue(const FEnvironmentCheckpointValue&,const FManifest&,const FRestore&) override;
    FStep RebuildBindings(const FRestore&) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const FRestore&) const override;
    uint64 GetRebuildSerial() const { return Serial; }
    void ResetForRun() { Target.reset(); Frozen.reset(); Installed.reset(); bReady=false; }
private:
    UEnvironmentWorldComponent& World;
    std::optional<FBarrier> Frozen;
    std::optional<FRestore> Target;
    std::optional<FEnvironmentCheckpointValue> Installed;
    uint64 Serial{};
    bool bReady{};
    bool Validate(const FEnvironmentCheckpointValue&,const FManifest&) const;
};
