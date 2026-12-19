#pragma once
#include "Contracts/CheckpointParticipant.h"
#include "World/Trees/TreeWorldTypes.h"

class UTreeWorldComponent;
struct FCheckpointEnvelope;
struct FCheckpointWorldInventory;

struct FTreeCheckpointEntry
{
    FTreeMaterialState State;
    FTreeMotionState Motion;
    FTransform Pose=FTransform::Identity;
};

struct FTreeCheckpointValue
{
    uint64 ConfigRevision{},Revision{},Epoch{},Generation{},LastRegion{},LastCut{},Serial{};
    FVector Center{};
    double Radius{};
    TArray<FTreeCheckpointEntry> Trees;
    uint64 Run{},Recovery{},Capture{},SpatialRevision{};
    double LogicalSeconds{};
    TArray<uint64> Retired;
    static bool Encode(const FTreeCheckpointValue& In,TArray<uint8>& Out);
    static std::optional<FTreeCheckpointValue> Decode(TConstArrayView<uint8> Bytes);
};

class FTreeCheckpointParticipant final : public experiment::checkpoint::CheckpointParticipant<FTreeCheckpointValue>
{
    using FBarrier=experiment::checkpoint::CaptureBarrier;
    using FProof=experiment::checkpoint::FreezeProof;
    using FManifest=experiment::checkpoint::CheckpointManifest;
    using FRestore=experiment::checkpoint::RestoreKey;
    using FStep=experiment::checkpoint::StepResult;
public:
    explicit FTreeCheckpointParticipant(UTreeWorldComponent& In) : World(In) {}
    experiment::checkpoint::DomainVersion GetVersion() const;
    bool AppendInventory(experiment::ExperimentPhase Phase,const FCheckpointEnvelope* Saved,
        FCheckpointWorldInventory& Out) const;
    FStep FreezeForCapture(const FBarrier&,FProof&) override;
    std::optional<FTreeCheckpointValue> CaptureCheckpointValue(const FManifest&,const FProof&) const override;
    void ReleaseFreeze(const FBarrier&) noexcept override;
    bool ValidateCheckpointValue(const FTreeCheckpointValue&,const FManifest&,const FRestore&) const override;
    FStep CancelAndDrain(const FRestore&) override;
    FStep RestoreCheckpointValue(const FTreeCheckpointValue&,const FManifest&,const FRestore&) override;
    FStep RebuildBindings(const FRestore&) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const FRestore&) const override;
    uint64 GetRebuildSerial() const { return RebuildSerial; }
    void ResetForRun() { Frozen.reset(); Target.reset(); Installed.reset(); bReady=false; }
private:
    UTreeWorldComponent& World;
    std::optional<FBarrier> Frozen;
    std::optional<FRestore> Target;
    std::optional<FTreeCheckpointValue> Installed;
    uint64 RebuildSerial{};
    bool bReady{};
    bool Validate(const FTreeCheckpointValue& Value,const FManifest& Manifest) const;
};
