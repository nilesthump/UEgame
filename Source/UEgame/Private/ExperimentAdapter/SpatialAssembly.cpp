#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Engine/World.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"

ASphericalWorldRoot* AExperimentWorldDirector::GetSpatialRoot() const
{
    return SpatialRoot.Get();
}

USphericalWorldConfig* AExperimentWorldDirector::LoadSpatialConfig() const
{
    return SphericalConfig.LoadSynchronous();
}

void AExperimentWorldDirector::CreateSpatialWorld()
{
    if (SpatialRoot.IsValid()) return;
    auto* Config = LoadSpatialConfig();
    if (!Config) return;
    FActorSpawnParameters Spawn;
    Spawn.Owner = this;
    auto* Root = GetWorld()->SpawnActor<ASphericalWorldRoot>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    if (Root && Root->InitializeSpatial(Config)) SpatialRoot = Root;
    else if (Root) Root->Destroy();
}

void AExperimentWorldDirector::ReleaseSpatialWorld()
{
    if (SpatialRoot.IsValid()) SpatialRoot->Destroy();
    SpatialRoot.Reset();
}
