#pragma once
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentProjectile.h"
#include "Combat/ExperimentWeapon.h"
#include "Contracts/CheckpointParticipant.h"

class UExperimentCombatWorldComponent;
struct FCombatSavedMember
{
    FCombatantRuntime Life;
    uint64 LastAction{};
    FWeaponRuntime Weapon;
};

// Retired projectile IDs remain in the allocation ledger. Only live flights
// are rebuilt. No callbacks, Engine handles or unexecuted intents are copied.
struct FCombatCheckpointValue
{
    uint64 Run{},Generation{},Capture{},SpatialRevision{},ConfigRevision{},Step{};
    double LogicalSeconds{};
    TArray<FCombatSavedMember> Members;
    TArray<FProjectileRuntime> Flights;
    TArray<uint64> Reserved;
    static bool Encode(const FCombatCheckpointValue& Value,TArray<uint8>& Bytes);
    static std::optional<FCombatCheckpointValue> Decode(TConstArrayView<uint8> Bytes);
};

class FCombatCheckpointParticipant final : public experiment::checkpoint::CheckpointParticipant<FCombatCheckpointValue>
{
    using FBarrier=experiment::checkpoint::CaptureBarrier;
    using FProof=experiment::checkpoint::FreezeProof;
    using FManifest=experiment::checkpoint::CheckpointManifest;
    using FRestore=experiment::checkpoint::RestoreKey;
    using FStep=experiment::checkpoint::StepResult;
public:
    explicit FCombatCheckpointParticipant(UExperimentCombatWorldComponent& Owner): World(Owner) {}
    experiment::checkpoint::DomainVersion GetVersion() const;
    FStep FreezeForCapture(const FBarrier&,FProof&) override;
    std::optional<FCombatCheckpointValue> CaptureCheckpointValue(const FManifest&,const FProof&) const override;
    void ReleaseFreeze(const FBarrier&) noexcept override;
    bool ValidateCheckpointValue(const FCombatCheckpointValue&,const FManifest&,const FRestore&) const override;
    FStep CancelAndDrain(const FRestore&) override;
    FStep RestoreCheckpointValue(const FCombatCheckpointValue&,const FManifest&,const FRestore&) override;
    FStep RebuildBindings(const FRestore&) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const FRestore&) const override;
private:
    UExperimentCombatWorldComponent& World;
    std::optional<FBarrier> Frozen;
    std::optional<FRestore> Target;
    std::optional<FCombatCheckpointValue> Installed;
    uint64 ReadySerial{};
    bool Validate(const FCombatCheckpointValue&,const FManifest&) const;
};
