#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Navigation/SphericalNavigationConfig.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "AI/Navigation/NavigationElement.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogSphericalNavigation,Log,All);

USphericalNavigationComponent::USphericalNavigationComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostPhysics;
}

USphericalNavigationComponent::FSource USphericalNavigationComponent::Install(
    UPrimitiveComponent& Source, TSharedPtr<const FSphericalNavGeometry> Snapshot)
{
    FSource Entry;
    Entry.Original=&Source;
    Entry.SourceTransform=Source.GetComponentTransform();
    Entry.SourceBounds=Source.Bounds.GetBox();
    Entry.Present=true;
    Entry.OriginalContributed=Source.CanEverAffectNavigation();
    Source.SetCanEverAffectNavigation(false);
    auto* Proxy=NewObject<USphericalNavGeometryComponent>(GetOwner());
    Proxy->SetSnapshot(MoveTemp(Snapshot));
    GetOwner()->AddInstanceComponent(Proxy);
    Proxy->RegisterComponent();
    Entry.Proxy=Proxy;
    return Entry;
}

void USphericalNavigationComponent::Withdraw(FSource& Entry)
{
    if (auto* Proxy=Entry.Proxy.Get()) Proxy->DestroyComponent();
    if (auto* Source=Entry.Original.Get()) Source->SetCanEverAffectNavigation(Entry.OriginalContributed);
    Entry.Present=false;
    Entry.Original.Reset();
    Entry.Proxy.Reset();
}

bool USphericalNavigationComponent::PrepareNavigation(uint64 Run, uint64 WorldGeneration,
    ASphericalWorldRoot& Root, const USphericalNavigationConfig& Configuration)
{
    if (Checkpoint.IsRecovering()) return false;
    return PrepareNavigationInternal(Run,WorldGeneration,Root,Configuration);
}

bool USphericalNavigationComponent::PrepareNavigationInternal(uint64 Run,uint64 WorldGeneration,
    ASphericalWorldRoot& Root,const USphericalNavigationConfig& Configuration)
{
    if (!Checkpoint.CanBindWorld(Root,Configuration,Run,WorldGeneration)) return false;
    if (IsBound() && Binding.Run==Run && Binding.WorldGeneration==WorldGeneration &&
        SpatialRoot.Get()==&Root && Config==&Configuration) return Status!=ESphericalNavResult::InvalidGeometry;
    for (double Value:{Configuration.MaximumChartErrorCm,Configuration.AgentRadiusCm,Configuration.AgentHalfHeightCm,
                       Configuration.MinimumWalkableFloorZ,Configuration.MaximumStepCm,Configuration.MaximumWorldSegmentCm})
        if (!FMath::IsFinite(Value)) return false;
    if (!IsInGameThread() || !Run || !GetOwner() || Root.GetWorld()!=GetWorld() ||
        !Root.GetResolvedFrameForRun(Run,WorldGeneration,Root.GetSpatialRevision()) ||
        Configuration.Revision<=0 || !(Configuration.MaximumChartErrorCm>0 && Configuration.AgentRadiusCm>0 &&
        Configuration.AgentHalfHeightCm>=Configuration.AgentRadiusCm && Configuration.MinimumWalkableFloorZ>0 &&
        Configuration.MinimumWalkableFloorZ<=1 && Configuration.MaximumStepCm>0 &&
        Configuration.MaximumWorldSegmentCm>0)) return false;
    const experiment::NavChartDomain NewChart{*Root.GetResolvedFrame(),Configuration.MinimumUpCosine,
        Configuration.MinimumHeightMeters,Configuration.MaximumHeightMeters};
    if (!experiment::NavChartMath::ValidateDomain(NewChart)) return false;
    auto* System=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    const auto Center=experiment::NavChartMath::NavToWorld(NewChart,{0,0,0});
    if (!System || !Center || System->IsActiveTilesGenerationEnabled() || System->ShouldGenerateNavigationEverywhere()) return false;
    TArray<const UPrimitiveComponent*> Originals{Root.GetSurface()};
    TArray<const UBoxComponent*> Walls;
    Root.GetAirWalls(Walls);
    if (!Originals[0] || Walls.Num()!=4 || !Root.GetPublicMapLayout()) return false;
    for (const auto* Wall:Walls) Originals.Add(Wall);
    TArray<TSharedPtr<const FSphericalNavGeometry>> Geometry;
    FBox Union(ForceInit);
    for (const auto* Source:Originals)
    {
        auto Mesh=FSphericalNavGeometry::FromCollision(*Source,NewChart,Configuration.MaximumChartErrorCm);
        if (!Mesh) return false;
        Union+=Mesh->Bounds;
        Geometry.Add(MoveTemp(Mesh));
    }
    CancelAndDrain();
    Config=&Configuration;
    Chart=NewChart;
    SpatialRoot=&Root;
    Binding={Run,WorldGeneration,Root.GetSpatialRevision(),static_cast<uint64>(Configuration.Revision),++Epoch};
    Status=ESphericalNavResult::PendingBuild;
    Coverage={Root.GetPublicMapLayout()->TownGate,Root.GetPublicMapLayout()->RoadMarker,
        FSphericalDataMapper::Centimeters(*Center)};
    for (int32 I=0; I<Originals.Num(); ++I)
        Baseline.Add(Install(*const_cast<UPrimitiveComponent*>(Originals[I]),MoveTemp(Geometry[I])));
    auto* Volume=GetWorld()->SpawnActor<ANavMeshBoundsVolume>();
    if (!Volume) { CancelAndDrain(); return false; }
    BoundsVolume=Volume;
    auto* Box=NewObject<UBoxComponent>(Volume);
    Volume->AddInstanceComponent(Box);
    Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Box->SetCanEverAffectNavigation(false);
    Box->SetBoxExtent(Union.GetExtent()+FVector(125,125,Configuration.AgentHalfHeightCm*2+125));
    Box->SetWorldLocation(Union.GetCenter());
    Box->RegisterComponent();
    System->OnNavigationBoundsUpdated(Volume);
    System->OnNavigationGenerationFinishedDelegate.AddDynamic(this,&USphericalNavigationComponent::OnGenerationFinished);
    DirtyFrame=GFrameCounter;
    Checkpoint.BindWorld(Root,Configuration,Run,WorldGeneration);
    return true;
}

bool USphericalNavigationComponent::IsBound() const
{
    return Config && Binding.Epoch && static_cast<uint64>(Config->Revision)==Binding.ConfigRevision && SpatialRoot.IsValid() &&
        SpatialRoot->GetResolvedFrameForRun(Binding.Run,Binding.WorldGeneration,Binding.SpatialRevision);
}

ESphericalNavResult USphericalNavigationComponent::GetBuildStatus() const
{
    if (!IsBound()) return ESphericalNavResult::InvalidBinding;
    if (!HasLiveSources() || (Status==ESphericalNavResult::Ready && !VerifyCoverage()))
        return ESphericalNavResult::InvalidGeometry;
    return Status;
}

bool USphericalNavigationComponent::AllowsNavigationMove() const
{
    return !Checkpoint.IsFrozen() && !Checkpoint.IsRecovering() && IsBound() && SpatialRoot->CanDriveMovement(Binding.Run,Binding.WorldGeneration);
}

uint64 USphericalNavigationComponent::GetCaptureSerial() const
{
    return Checkpoint.GetCaptureSerial()+(SpatialRoot.IsValid()?SpatialRoot->GetCheckpointParticipant().GetCaptureSerial():0);
}

FVector USphericalNavigationComponent::GetSphereCenterCm() const
{
    return FSphericalDataMapper::Centimeters(Chart.frame.centerMeters);
}

bool USphericalNavigationComponent::BackendSupportsDomain() const
{
    const auto Scale=experiment::NavChartMath::ScaleBounds(Chart);
    const auto* Mesh=Backend.Get();
    if (!Scale || !Mesh || Mesh->GetRuntimeGenerationMode()!=ERuntimeGenerationType::Dynamic)
    {
        UE_LOG(LogSphericalNavigation,Display,TEXT("Chart binding requires a dynamic Recast backend, got %s"),*GetNameSafe(Mesh));
        return false;
    }
    const double Slope=FMath::Acos(Config->MinimumWalkableFloorZ);
    const double Limit=FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(Slope)/Scale->maximumHorizontalScale));
    const bool Safe=Mesh->AgentRadius>=Config->AgentRadiusCm*Scale->maximumHorizontalScale+Config->MaximumChartErrorCm &&
        Mesh->AgentHeight>=Config->AgentHalfHeightCm*2 && Mesh->AgentMaxSlope<=Limit &&
        Mesh->GetAgentMaxStepHeight(ENavigationDataResolution::Default)<=Config->MaximumStepCm;
    UE_LOG(LogSphericalNavigation,Display,TEXT("Recast profile radius %.1f, height %.1f, slope %.2f, step %.1f; chart clearance %s"),
        Mesh->AgentRadius,Mesh->AgentHeight,Mesh->AgentMaxSlope,Mesh->GetAgentMaxStepHeight(ENavigationDataResolution::Default),
        Safe?TEXT("accepted"):TEXT("rejected"));
    return Safe;
}

bool USphericalNavigationComponent::HasLiveSources() const
{
    auto Live=[](const FSource& S) {
        const auto* Source=S.Original.Get();
        return S.Present && Source && Source->IsRegistered() && Source->IsQueryCollisionEnabled() &&
            Source->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block &&
            Source->GetComponentTransform().Equals(S.SourceTransform,KINDA_SMALL_NUMBER) &&
            Source->Bounds.GetBox().Equals(S.SourceBounds,KINDA_SMALL_NUMBER) &&
            S.Proxy.IsValid() && S.Proxy->IsRegistered() && S.Proxy->IsNavigationRelevant();
    };
    for (const auto& S:Baseline) if (!Live(S)) return false;
    for (const auto& Pair:Obstacles) if (Pair.Value.Present && !Live(Pair.Value)) return false;
    return true;
}

bool USphericalNavigationComponent::VerifyCoverage() const
{
    auto* System=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!Backend.IsValid() || !System) return false;
    auto Indexed=[&](const FSource& S) {
        return S.Proxy.IsValid() && System->GetNavOctreeIdForElement(FNavigationElementHandle(S.Proxy.Get()))!=nullptr;
    };
    for (const auto& S:Baseline) if (!Indexed(S))
    {
        UE_LOG(LogSphericalNavigation,Display,TEXT("Missing chart octree entry for %s"),*GetNameSafe(S.Original.Get()));
        return false;
    }
    for (const auto& Pair:Obstacles) if (Pair.Value.Present && !Indexed(Pair.Value)) return false;
    for (const auto& World:Coverage)
    {
        const auto Nav=experiment::NavChartMath::WorldToNav(Chart,FSphericalDataMapper::Meters(World));
        if (!Nav) return false;
        FNavLocation Projected;
        const FVector Position=FSphericalDataMapper::Centimeters(*Nav);
        if (!Backend->ProjectPoint(Position,Projected,FVector(75,75,80)))
        {
            UE_LOG(LogSphericalNavigation,Display,TEXT("Required cap waypoint has no polygon at %s"),*Position.ToString());
            return false;
        }
    }
    return true;
}

void USphericalNavigationComponent::OnGenerationFinished(ANavigationData* Data)
{
    if (Data && Data==Backend.Get()) GenerationFinished=true;
}

void USphericalNavigationComponent::TickComponent(float DeltaTime,ELevelTick TickType,
    FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime,TickType,TickFunction);
    if (!Binding.Epoch) return;
    if (!IsBound()) { CancelAndDrain(); return; }
    auto* System=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!System || !BoundsVolume.IsValid()) { CancelAndDrain(); return; }
    for (const auto& S:Baseline)
        if (!S.Original.IsValid() || !S.Proxy.IsValid()) { CancelAndDrain(); return; }
    // A missing collider is not a material transaction. Keep the committed key
    // for explicit removal and refuse to publish even an unrelated rebuild.
    if (!HasLiveSources()) return;
    if (Status==ESphericalNavResult::PendingBuild && GFrameCounter>DirtyFrame+1)
    {
        if (!Backend.IsValid() && !PublishedRevision)
        {
            // Runtime volume and immutable proxies are registered before selecting
            // the single configured backend. No world position is used for selection.
            Backend=Cast<ARecastNavMesh>(System->GetDefaultNavDataInstance(FNavigationSystem::Create));
            if (!BackendSupportsDomain()) { Status=ESphericalNavResult::InvalidGeometry; return; }
            Backend->RebuildAll();
            Backend->EnsureBuildCompletion();
            GenerationFinished=true;
        }
        if (GenerationFinished && !System->HasDirtyAreasQueued() && !System->IsNavigationBuildInProgress() &&
            !System->IsNavigationBuildingLocked())
        {
            if (VerifyCoverage())
            {
                Dirty.Reset();
                ++PublishedRevision;
                Status=ESphericalNavResult::Ready;
            }
            else Status=ESphericalNavResult::InvalidGeometry;
        }
    }
    // Native paths retain their Recast identity and are observed without rewriting
    // their points. Invalidate independent world paths only after removing records.
    TArray<FNavPathSharedPtr> Invalid;
    for (auto It=Routes.CreateIterator(); It; ++It)
        if (!It.Value().Native->IsValid()) { Invalid.Add(It.Value().World); It.RemoveCurrent(); }
    for (const auto& Path:Invalid) Path->Invalidate();
}

void USphericalNavigationComponent::CancelAndDrain()
{
    Binding={};
    Status=ESphericalNavResult::InvalidBinding;
    TMap<uint64,FRouteRecord> OldRoutes=MoveTemp(Routes);
    for (auto& Pair:OldRoutes) Pair.Value.World->Invalidate();
    if (auto* System=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
        System->OnNavigationGenerationFinishedDelegate.RemoveDynamic(this,&USphericalNavigationComponent::OnGenerationFinished);
    if (auto* Mesh=Backend.Get()) Mesh->CancelBuild();
    for (auto& S:Baseline) Withdraw(S);
    for (auto& Pair:Obstacles) Withdraw(Pair.Value);
    if (auto* Volume=BoundsVolume.Get()) Volume->Destroy();
    // A new binding performs a full build before accepting its first query.
    BoundsVolume.Reset(); Backend.Reset(); SpatialRoot.Reset();
    Baseline.Reset(); Obstacles.Reset(); AcceptedOrder.Reset(); RestoredGoals.Reset(); Coverage.Reset(); Dirty.Reset();
    PublishedRevision=0; GenerationFinished=false;
}

void USphericalNavigationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    CancelAndDrain();
    Config=nullptr;
    Super::EndPlay(Reason);
}
