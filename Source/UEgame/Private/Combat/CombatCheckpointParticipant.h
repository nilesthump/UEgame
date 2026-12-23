#pragma once
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentProjectile.h"
#include "Combat/ExperimentWeapon.h"
#include "Contracts/CheckpointParticipant.h"

class UExperimentCombatWorldComponent;
class ASphericalWorldRoot;
struct FCheckpointEnvelope;
struct FCheckpointWorldInventory;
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
    bool bClosed{};
    bool IsRevisit() const { return Members.Num()==3; }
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
    bool ConfigureRun(uint64 Run,uint64 SpatialRevision,UExperimentCombatConfig& Config,
        ASphericalWorldRoot* Root,double CutLimitCm);
    experiment::checkpoint::DomainVersion GetVersion() const;
    static constexpr uint64 FirstProjectile=1000000;
    static constexpr uint64 FirstRevisitProjectile=2000000;
    uint64 NextProjectile() const;
    bool AppendInventory(const FCheckpointEnvelope* Saved,FCheckpointWorldInventory& Out) const;
    FStep FreezeForCapture(const FBarrier&,FProof&) override;
    std::optional<FCombatCheckpointValue> CaptureCheckpointValue(const FManifest&,const FProof&) const override;
    void ReleaseFreeze(const FBarrier&) noexcept override;
    bool ValidateCheckpointValue(const FCombatCheckpointValue&,const FManifest&,const FRestore&) const override;
    FStep CancelAndDrain(const FRestore&) override;
    FStep RestoreCheckpointValue(const FCombatCheckpointValue&,const FManifest&,const FRestore&) override;
    FStep RebuildBindings(const FRestore&) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const FRestore&) const override;
private:
    friend class UExperimentCombatWorldComponent;
    void BeginBinding(FSphericalMotionKey Key);
    UExperimentCombatWorldComponent& World;
    struct FIdentity
    {
        uint64 Entity{},Weapon{};
        experiment::CombatRole Role{};
    };
    TArray<FIdentity> RescueRoster;
    uint64 RunId{},Spatial{},ConfigRevision{};
    experiment::SphericalFrame Frame;
    double LimitCm{};
    std::optional<FBarrier> Frozen;
    std::optional<FRestore> Target;
    std::optional<FCombatCheckpointValue> Installed;
    uint64 ReadySerial{};
    bool Closed() const;
    uint64 SessionBatch() const;
    bool Validate(const FCombatCheckpointValue&,const FManifest&) const;
};
