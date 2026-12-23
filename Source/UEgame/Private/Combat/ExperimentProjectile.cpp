#include "Combat/ExperimentProjectile.h"
#include "Combat/CombatDataMapper.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

AExperimentProjectile::AExperimentProjectile()
{
    PrimaryActorTick.bCanEverTick=false;
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProjectileGeometry"));
    SetRootComponent(Visual);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetGenerateOverlapEvents(false);
}

bool AExperimentProjectile::InitializeLaunch(const FProjectileRuntime& In,const UExperimentCombatConfig& Config)
{
    if (Flight.Entity || In.bEnded || !In.Entity || !In.SpatialRevision || In.ConfigRevision!=uint64(Config.Revision) ||
        !In.Action.source.run || !In.Action.source.entity || !In.Action.source.generation || !In.Action.serial ||
        (In.Move!=experiment::CombatMove::Fireball && In.Move!=experiment::CombatMove::Rock) ||
        In.Launch.rangeMeters!=Config.ProjectileRangeMeters ||
        !experiment::LatitudeTrajectory::SampleAtDistance(In.Launch,In.Launch.rangeMeters)) return false;
    Flight=In;
    const bool bFire=In.Move==experiment::CombatMove::Fireball;
    Visual->SetStaticMesh(bFire ? Config.FireMesh.Get() : Config.RockMesh.Get());
    if (auto* Material=Visual->CreateDynamicMaterialInstance(0))
        Material->SetVectorParameterValue(TEXT("Color"),bFire ? FLinearColor(1,.12f,.01f) : FLinearColor(.24f,.19f,.14f));
    SetActorScale3D(FVector(Config.ProjectileRadiusCm/50.));
    return CommitAdvance(In.Travelled);
}

TOptional<FVector> AExperimentProjectile::SamplePath(double DistanceMeters) const
{
    const auto Point=experiment::LatitudeTrajectory::SampleAtDistance(Flight.Launch,DistanceMeters);
    if (!Point) return {};
    return FCombatDataMapper::Centimeters(Point->positionMeters);
}

bool AExperimentProjectile::CommitAdvance(double DistanceMeters)
{
    if (!Flight.Entity || Flight.bEnded || DistanceMeters<Flight.Travelled) return false;
    const auto Sample=SamplePath(DistanceMeters);
    // A swing or contact boundary may leave a substep shorter than UE's
    // transform tolerance. A no-op move is valid only at the sampled pose.
    if (!Sample || !IsValid(Visual) || !Visual->IsRegistered() ||
        (!SetActorLocation(*Sample) && !GetActorLocation().Equals(*Sample))) return false;
    Flight.Travelled=DistanceMeters;
    return true;
}

bool AExperimentProjectile::EndOnce()
{
    if (!Flight.Entity || Flight.bEnded) return false;
    Flight.bEnded=true;
    SetActorHiddenInGame(true);
    return true;
}
