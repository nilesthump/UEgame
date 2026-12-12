#pragma once
#include "CoreMinimal.h"
#include "Contracts/CheckpointParticipant.h"
#include "experiment/Spherical/SphericalMath.h"

class ASphericalWorldRoot;

struct FSphericalCheckpointValue
{
    FString ConfigPath;
    uint64 SpatialRevision{};
    experiment::SphericalFrame Frame{};
    static bool Encode(const FSphericalCheckpointValue& Value,TArray<uint8>& Out);
    static std::optional<FSphericalCheckpointValue> Decode(TConstArrayView<uint8> Bytes);
};

// The local cap and public layout are immutable within a spatial revision.
// Store the reference, then verify the actual rebuilt shape and collision.
class FSphericalCheckpointParticipant final : public experiment::checkpoint::CheckpointParticipant<FSphericalCheckpointValue>
{
    using FBarrier = experiment::checkpoint::CaptureBarrier;
    using FManifest = experiment::checkpoint::CheckpointManifest;
    using FProof = experiment::checkpoint::FreezeProof;
    using FRestore = experiment::checkpoint::RestoreKey;
    using FStep = experiment::checkpoint::StepResult;
public:
    explicit FSphericalCheckpointParticipant(ASphericalWorldRoot& Owner) : Root(Owner) {}
    void BindRun(uint64 InRun,uint64 InGeneration);
    bool IsCurrentWorld(uint64 InRun, uint64 InGeneration) const
    {
        return Run && Run == InRun && Generation == InGeneration && (!Operation || bRebuilt);
    }
    bool IsCaptureFrozen() const { return Frozen.has_value(); }
    bool HasRecoveryOperation() const { return Operation.has_value(); }
    uint64 GetCaptureSerial() const { return CaptureSerial; }
    experiment::checkpoint::DomainVersion GetVersion() const;
    FStep FreezeForCapture(const FBarrier& Barrier,FProof& Proof) override;
    std::optional<FSphericalCheckpointValue> CaptureCheckpointValue(const FManifest& Manifest,const FProof& Proof) const override;
    void ReleaseFreeze(const FBarrier& Barrier) noexcept override;
    bool ValidateCheckpointValue(const FSphericalCheckpointValue& Value,const FManifest& Manifest,const FRestore& Target) const override;
    FStep CancelAndDrain(const FRestore& Target) override;
    FStep RestoreCheckpointValue(const FSphericalCheckpointValue& Value,const FManifest& Manifest,const FRestore& Target) override;
    FStep RebuildBindings(const FRestore& Target) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const FRestore& Target) const override;
private:
    ASphericalWorldRoot& Root;
    uint64 Run{}, Generation{}, RebuildSerial{}, CaptureSerial{};
    std::optional<FBarrier> Frozen;
    std::optional<FRestore> Operation;
    bool bInstalled=false, bRebuilt=false;
};
