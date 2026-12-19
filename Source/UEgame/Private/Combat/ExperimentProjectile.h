#pragma once
#include "GameFramework/Actor.h"
#include "experiment/Combat/CombatRules.h"
#include "experiment/Combat/LatitudeTrajectory.h"
#include "ExperimentProjectile.generated.h"

class UExperimentCombatConfig;
class UStaticMeshComponent;
struct FProjectileRuntime
{
    uint64 Entity{}, SpatialRevision{}, ConfigRevision{};
    experiment::CombatActionKey Action;
    experiment::CombatMove Move{};
    experiment::LatitudeLaunch Launch;
    double Travelled{};
    bool bEnded{};
};

UCLASS()
class AExperimentProjectile final : public AActor
{
    GENERATED_BODY()
public:
    AExperimentProjectile();
    const FProjectileRuntime& ReadFlight() const { return Flight; }
    TOptional<FVector> SamplePath(double DistanceMeters) const;
private:
    friend class UExperimentCombatWorldComponent;
    friend class FCombatCheckpointParticipant;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
    FProjectileRuntime Flight;
    bool InitializeLaunch(const FProjectileRuntime& In,const UExperimentCombatConfig& Config);
    bool CommitAdvance(double DistanceMeters);
    bool EndOnce();
};
