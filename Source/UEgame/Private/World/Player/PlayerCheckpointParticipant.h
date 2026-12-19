#pragma once
#include "CoreMinimal.h"
#include "Contracts/CheckpointParticipant.h"
#include "Contracts/MaterialTransaction.h"
#include "World/Player/PlayerCombatInput.h"

class AExperimentCharacter;
class ASphericalWorldRoot;
class UExperimentPlayerConfig;
class UPrimitiveComponent;

// Runtime handles, physical key states and unconsumed input never enter the file.
// A nonempty support key names a committed material collider. Otherwise a
// grounded mode requires the bound spherical terrain itself.
struct FPlayerCheckpointValue
{
    FString ConfigPath;
    uint64 ConfigRevision{},SpatialRevision{},Run{},Generation{},Capture{},Entity{},EntityGeneration{};
    double LogicalSeconds{};
    FVector Location{ForceInit},Velocity{ForceInit},PendingLaunch{ForceInit},PendingImpulse{ForceInit},PendingForce{ForceInit};
    FQuat Orientation{FQuat::Identity};
    FRotator Control{ForceInit};
    uint8 Mode{},FirstPerson{};
    int32 JumpCount{};
    float MaxSpeed{};
    experiment::material::GeometryKey Support;
    uint64 LastOccurrence{},LastDodge{},DodgeSerial{},StartOrder{};
    double Started{},WindowEnd{},RemainingCm{},Speed{};
    FVector DodgeDirection{ForceInit};
    bool operator==(const FPlayerCheckpointValue&) const = default;
    bool IsWellFormed() const;
    static bool Encode(const FPlayerCheckpointValue&,TArray<uint8>&);
    static std::optional<FPlayerCheckpointValue> Decode(TConstArrayView<uint8>);
};

class FPlayerCheckpointParticipant final : public experiment::checkpoint::CheckpointParticipant<FPlayerCheckpointValue>
{
    using FBarrier=experiment::checkpoint::CaptureBarrier;
    using FProof=experiment::checkpoint::FreezeProof;
    using FManifest=experiment::checkpoint::CheckpointManifest;
    using FRestore=experiment::checkpoint::RestoreKey;
    using FStep=experiment::checkpoint::StepResult;
    using FGeometryKey=experiment::material::GeometryKey;
public:
    explicit FPlayerCheckpointParticipant(AExperimentCharacter& Owner) : Character(Owner) {}
    experiment::checkpoint::DomainVersion GetVersion() const;
    static experiment::checkpoint::EntityVersion GetEntityVersion();
    bool IsRestoring() const { return Target.has_value() && !ReadySerial; }
    bool IsFrozen() const { return Frozen.has_value(); }
    // B08 resolves a support through the current material registry. Never
    // substitute an unrelated component at the same point in space.
    TFunction<std::optional<FGeometryKey>(const UPrimitiveComponent&)> IdentifySupport;

    FStep FreezeForCapture(const FBarrier&,FProof&) override;
    std::optional<FPlayerCheckpointValue> CaptureCheckpointValue(const FManifest&,const FProof&) const override;
    void ReleaseFreeze(const FBarrier&) noexcept override;
    bool ValidateCheckpointValue(const FPlayerCheckpointValue&,const FManifest&,const FRestore&) const override;
    FStep CancelAndDrain(const FRestore&) override;
    FStep RestoreCheckpointValue(const FPlayerCheckpointValue&,const FManifest&,const FRestore&) override;
    FStep RebuildBindings(const FRestore&) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const FRestore&) const override;

private:
    friend class AExperimentCharacter;
    AExperimentCharacter& Character;
    TWeakObjectPtr<ASphericalWorldRoot> Root;
    TWeakObjectPtr<UExperimentPlayerConfig> Config;
    FSphericalMotionKey Binding;
    std::optional<FBarrier> Frozen;
    std::optional<FRestore> Target;
    std::optional<FPlayerCheckpointValue> Installed;
    uint64 ReadySerial{},ViewRevision{};
    void BeginBinding(FSphericalMotionKey,ASphericalWorldRoot&,UExperimentPlayerConfig&);
    bool CanRebind(FSphericalMotionKey,const ASphericalWorldRoot&,const UExperimentPlayerConfig&) const;
    bool IsBound() const;
    bool ReadSupport(FGeometryKey& Out) const;
    bool ApplyPose(const FPlayerCheckpointValue&);
    bool LivePoseReady() const;
};
