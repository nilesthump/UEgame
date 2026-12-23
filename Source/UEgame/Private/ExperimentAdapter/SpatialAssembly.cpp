#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Engine/World.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Navigation/SphericalNavigationConfig.h"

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

bool AExperimentWorldDirector::PrepareWorldNavigation(uint64 Run, uint64 Generation)
{
    if (!NavigationConfig)
        NavigationConfig = LoadObject<USphericalNavigationConfig>(nullptr,
            TEXT("/Game/UEgame/World/Navigation/DA_SphericalNavigation.DA_SphericalNavigation"));
    return SpatialRoot.IsValid() && NavigationConfig && WorldNavigation->PrepareNavigation(
        Run, Generation, *SpatialRoot.Get(), *NavigationConfig);
}

void AExperimentWorldDirector::ReleaseSpatialWorld()
{
    ReleasePlayerAssembly();
    if (WorldNavigation) WorldNavigation->CancelAndDrain();
    ReleaseLandscape();
    if (SpatialRoot.IsValid()) SpatialRoot->Destroy();
    SpatialRoot.Reset();
}
