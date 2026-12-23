#pragma once
#include "Contracts/CheckpointParticipant.h"
#include "World/Goblin/GoblinBehaviorComponent.h"
#include "World/Goblin/UnarmedAttackComponent.h"

class UEncounterBehaviorComponent;
struct FCheckpointEnvelope;
struct FCheckpointWorldInventory;

struct FGoblinSavedMember
{
    uint64 Entity{};
    FVector Location{},Velocity{},PendingLaunch{},PendingImpulse{},PendingForce{};
    FQuat Rotation=FQuat::Identity;
    uint8 Movement{};
    FGoblinBehaviorState Behavior;
    TOptional<FGoblinPunch> Punch;
};

struct FGoblinCheckpointValue
{
    uint64 Run{},Generation{},Capture{},SpatialRevision{},ConfigRevision{};
    double LogicalSeconds{};
    experiment::GoblinTargetCursor Target;
    bool bStarted{};
    TArray<FGoblinSavedMember> Members;
    static bool Encode(const FGoblinCheckpointValue& Value,TArray<uint8>& Bytes);
    static std::optional<FGoblinCheckpointValue> Decode(TConstArrayView<uint8> Bytes);
};

class FGoblinCheckpointParticipant final : public experiment::checkpoint::CheckpointParticipant<FGoblinCheckpointValue>
{
    using FBarrier=experiment::checkpoint::CaptureBarrier;
    using FProof=experiment::checkpoint::FreezeProof;
    using FManifest=experiment::checkpoint::CheckpointManifest;
    using FRestore=experiment::checkpoint::RestoreKey;
    using FStep=experiment::checkpoint::StepResult;
public:
    explicit FGoblinCheckpointParticipant(UEncounterBehaviorComponent& Owner): Encounter(Owner) {}
    void BeginBinding(FSphericalMotionKey Key);
    bool AppendInventory(experiment::ExperimentPhase Phase,const FCheckpointEnvelope* Saved,
        FCheckpointWorldInventory& Out) const;
    experiment::checkpoint::DomainVersion GetVersion() const;
    FStep FreezeForCapture(const FBarrier&,FProof&) override;
    std::optional<FGoblinCheckpointValue> CaptureCheckpointValue(const FManifest&,const FProof&) const override;
    void ReleaseFreeze(const FBarrier&) noexcept override;
    bool ValidateCheckpointValue(const FGoblinCheckpointValue&,const FManifest&,const FRestore&) const override;
    FStep CancelAndDrain(const FRestore&) override;
    FStep RestoreCheckpointValue(const FGoblinCheckpointValue&,const FManifest&,const FRestore&) override;
    FStep RebuildBindings(const FRestore&) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const FRestore&) const override;
private:
    UEncounterBehaviorComponent& Encounter;
    // The first town checkpoint can fail after the six rescue actors have
    // been released. Keep the validation inputs without owning those actors.
    FSphericalMotionKey Source;
    FVector SphereCenter{};
    uint64 ConfigRevision{};
    double Windup{},PunchDuration{};
    std::optional<FBarrier> Frozen;
    std::optional<FRestore> Target;
    std::optional<FGoblinCheckpointValue> Installed;
    uint64 ReadySerial{};
    bool Validate(const FGoblinCheckpointValue&,const FManifest&) const;
};
