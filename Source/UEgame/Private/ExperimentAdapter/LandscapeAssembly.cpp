#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentPresentationComponent.h"
#include "Environment/EnvironmentTransitionComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

bool AExperimentWorldDirector::PrepareLandscape(uint64 Run,uint64 Recovery)
{
    auto* Wood=TreeConfig.LoadSynchronous();
    auto* Region=EnvironmentConfig.LoadSynchronous();
    auto* Root=GetSpatialRoot();
    if (!IsValid(Root) || !IsValid(Wood) || !IsValid(Region) || !Root->GetSurface() ||
        !Wood->ValidateConfig() || !Region->ValidateConfig() || !WorldNavigation->GetBinding().Epoch) return false;
    const auto* Frame=Root->GetResolvedFrameForRun(Run,Recovery,Root->GetSpatialRevision());
    if (!Frame) return false;
    using Map=FSphericalDataMapper;
    const FVector Center=Map::Centimeters(Frame->centerMeters);
    const FVector East=Map::ToVector(Frame->east);
    const FVector North=Map::ToVector(Frame->north);
    const FVector Axis=Map::ToVector(Frame->up);
    auto Project=[&](TConstArrayView<FVector2D> Sites,TArray<FTransform>& Out)
    {
        if (Sites.IsEmpty()) return false;
        for (const auto Site:Sites)
        {
            if (Site.ContainsNaN()) return false;
            const FVector Up=(Axis*Frame->radiusMeters+East*Site.X+North*Site.Y).GetSafeNormal();
            const FVector Approx=Center+Up*(100.*Frame->radiusMeters);
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByObjectType(Hit,Approx+Up*200.,Approx-Up*200.,
                FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(ForestGround),true)) ||
                Hit.GetComponent()!=Root->GetSurface() || Hit.ImpactNormal.Dot(Up)<.9)
                return false;
            Out.Emplace(FRotationMatrix::MakeFromZX(Up,East).ToQuat(),Hit.ImpactPoint);
        }
        return true;
    };
    TArray<FTransform> Bases,Patches;
    if (!Project(Wood->TrunkSitesMeters,Bases) || !Project(Region->GrassSitesMeters,Patches)) return false;
    TWeakObjectPtr<UTreeWorldComponent> Stand(Forest);
    auto Reserve=[Stand,Next=uint64(1000)]() mutable -> uint64
    {
        if (!Stand.IsValid()) return 0;
        Next=FMath::Max(Next,Stand->GetNextTreeEntity());
        return Next<100000 ? Next++ : 0;
    };
    if (!Forest->ResetForest(Run,Recovery,Center,100.*Frame->radiusMeters,*Wood,Bases,
        MoveTemp(Reserve),WorldNavigation)) return false;
    return Environment->BeginEpoch(Forest,Region,{Run,Recovery,1,1},Center,Root->GetSpatialRevision(),Patches,100000) &&
        UpdateLandscape();
}

bool AExperimentWorldDirector::UpdateLandscape()
{
    return Weather->ApplyCommittedView(*Environment);
}

void AExperimentWorldDirector::ReleaseLandscape()
{
    bLandscapeStarted=bLandscapeFailed=false;
    Era->CancelJob();
    Weather->ClearEffects();
    Environment->ResetEnvironment();
    Forest->ClearForest();
}
