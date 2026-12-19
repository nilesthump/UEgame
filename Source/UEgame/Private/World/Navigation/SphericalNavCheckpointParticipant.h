#pragma once
#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "Contracts/CheckpointParticipant.h"
#include "Contracts/MaterialTransaction.h"

class ASphericalWorldRoot;
class USphericalNavigationComponent;
class USphericalNavigationConfig;
struct FSphericalObstacleUpdate;

struct FSphericalNavObstacleValue
{
    experiment::material::GeometryKey Key;
    bool Present{};
    bool operator==(const FSphericalNavObstacleValue&) const = default;
};
struct FSphericalNavGoalValue
{
    uint64 Entity{}, Generation{}, GoalRevision{};
    FVector WorldGoal{ForceInit};
    bool operator==(const FSphericalNavGoalValue&) const = default;
};
struct FSphericalNavCheckpointValue
{
    FString ConfigPath;
    uint64 ConfigRevision{}, SpatialRevision{};
    TArray<FSphericalNavObstacleValue> Geometry;
    TArray<FSphericalNavGoalValue> Goals;
    bool operator==(const FSphericalNavCheckpointValue&) const = default;
    static bool Encode(const FSphericalNavCheckpointValue& Value,TArray<uint8>& Out);
    static std::optional<FSphericalNavCheckpointValue> Decode(TConstArrayView<uint8> Bytes);
};

class FSphericalNavCheckpointParticipant final : public experiment::checkpoint::CheckpointParticipant<FSphericalNavCheckpointValue>
{
    using FBarrier=experiment::checkpoint::CaptureBarrier;
    using FManifest=experiment::checkpoint::CheckpointManifest;
    using FProof=experiment::checkpoint::FreezeProof;
    using FRestore=experiment::checkpoint::RestoreKey;
    using FStep=experiment::checkpoint::StepResult;
public:
    using FGeometryResolver=TFunction<FStep(const experiment::material::GeometryKey&,FSphericalObstacleUpdate&)>;
    explicit FSphericalNavCheckpointParticipant(USphericalNavigationComponent& Owner) : Nav(Owner) {}
    void SetGeometryResolver(FGeometryResolver InResolver) { Resolve=MoveTemp(InResolver); }
    bool IsFrozen() const { return Frozen.has_value(); }
    bool IsRecovering() const { return Target.has_value() && !ReadyEpoch; }
    uint64 GetCaptureSerial() const { return CaptureSerial; }
    experiment::checkpoint::DomainVersion GetVersion() const;
    FStep FreezeForCapture(const FBarrier&,FProof&) override;
    std::optional<FSphericalNavCheckpointValue> CaptureCheckpointValue(const FManifest&,const FProof&) const override;
    void ReleaseFreeze(const FBarrier&) noexcept override;
    bool ValidateCheckpointValue(const FSphericalNavCheckpointValue&,const FManifest&,const FRestore&) const override;
    FStep CancelAndDrain(const FRestore&) override;
    FStep RestoreCheckpointValue(const FSphericalNavCheckpointValue&,const FManifest&,const FRestore&) override;
    FStep RebuildBindings(const FRestore&) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const FRestore&) const override;
private:
    friend class USphericalNavigationComponent;
    bool CanBindWorld(const ASphericalWorldRoot& Root,const USphericalNavigationConfig& Config,uint64 Run,uint64 Generation) const;
    void BindWorld(ASphericalWorldRoot& Root,const USphericalNavigationConfig& Config,uint64 Run,uint64 Generation);
    USphericalNavigationComponent& Nav;
    TWeakObjectPtr<ASphericalWorldRoot> Root;
    TWeakObjectPtr<const USphericalNavigationConfig> Config;
    FGeometryResolver Resolve;
    TSet<uint64> RetiredRuns;
    uint64 Run{},Generation{},ReadyEpoch{},ReadyRevision{},CaptureSerial{};
    std::optional<FBarrier> Frozen;
    std::optional<FRestore> Target;
    std::optional<FSphericalNavCheckpointValue> Installed;
    bool bGeometryInstalled{};
};
