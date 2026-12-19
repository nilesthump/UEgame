#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Navigation/SphericalNavigationConfig.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "World/Movement/SphericalCharacterMovementComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"

bool USphericalNavigationComponent::RouteCrossesDirty(const FNavigationPath& NativePath) const
{
    const auto& Points=NativePath.GetPathPoints();
    for (const FBox& Area:Dirty)
        for (int32 I=1; I<Points.Num(); ++I)
        {
            const FVector A=Points[I-1].Location, B=Points[I].Location;
            if (Area.IsInsideOrOn(A) || Area.IsInsideOrOn(B) || FMath::LineBoxIntersection(Area,A,B,B-A)) return true;
        }
    return false;
}

bool USphericalNavigationComponent::ProjectWorldRoute(const FNavigationPath& NativePath,
    FNavigationPath& WorldPath, const AActor* MovingAgent) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SphericalNavGround),true,MovingAgent);
    const FVector Center=GetSphereCenterCm();
    const auto Scales=experiment::NavChartMath::ScaleBounds(Chart);
    if (!Scales) return false;
    const double MaxNavSegment=Config->MaximumWorldSegmentCm*FMath::Min(1.0,Scales->minimumHorizontalScale);
    FVector PreviousCenter=FVector::ZeroVector;
    const auto Capsule=FCollisionShape::MakeCapsule(Config->AgentRadiusCm,Config->AgentHalfHeightCm);
    const auto& Points=NativePath.GetPathPoints();
    for (int32 I=1; I<Points.Num(); ++I)
    {
        const FVector A=Points[I-1].Location, B=Points[I].Location;
        const double Distance=FVector::Distance(A,B);
        if (!FMath::IsFinite(Distance) || Distance/MaxNavSegment>32768) return false;
        const int32 Steps=FMath::Max(1,FMath::CeilToInt(Distance/MaxNavSegment));
        for (int32 J=(I==1?0:1); J<=Steps; ++J)
        {
            const FVector Nav=FMath::Lerp(A,B,double(J)/Steps);
            const auto Projected=experiment::NavChartMath::NavToWorld(Chart,FSphericalDataMapper::Meters(Nav));
            if (!Projected) return false;
            const FVector P=FSphericalDataMapper::Centimeters(*Projected), Up=(P-Center).GetSafeNormal();
            const double Depth=Config->MaximumStepCm+Config->MaximumChartErrorCm+15;
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByChannel(Hit,P+Up*Depth,P-Up*Depth,ECC_Visibility,Query) ||
                FVector::DotProduct(Hit.ImpactNormal,Up)<Config->MinimumWalkableFloorZ) return false;
            const FVector CapsuleCenter=Hit.ImpactPoint+Up*(Config->AgentHalfHeightCm+Config->MaximumChartErrorCm+2);
            const FQuat Rotation=FQuat::FindBetweenNormals(FVector::UpVector,Up);
            if (GetWorld()->OverlapBlockingTestByChannel(CapsuleCenter,Rotation,ECC_Pawn,Capsule,Query)) return false;
            if (!WorldPath.GetPathPoints().IsEmpty() && GetWorld()->SweepTestByChannel(
                PreviousCenter,CapsuleCenter,Rotation,ECC_Pawn,Capsule,Query)) return false;
            PreviousCenter=CapsuleCenter;
            WorldPath.GetPathPoints().Add(FNavPathPoint(Hit.ImpactPoint));
        }
    }
    WorldPath.EnableRecalculationOnInvalidation(false);
    WorldPath.MarkReady();
    return WorldPath.IsValid();
}

ESphericalNavResult USphericalNavigationComponent::FindRoute(const FSphericalNavBinding& Expected,uint64 Entity,uint64 EntityGeneration,
    uint64 GoalRevision,FVector StartFeetWorld,FVector GoalFeetWorld,FSphericalRoute& Out,const AActor* MovingAgent)
{
    Out={};
    if (!IsInGameThread() || !IsBound() || Binding!=Expected || !Entity || !EntityGeneration || !GoalRevision) return ESphericalNavResult::InvalidBinding;
    if (!AllowsNavigationMove()) return ESphericalNavResult::Suspended;
    const auto Build=GetBuildStatus();
    if (Build==ESphericalNavResult::InvalidGeometry || !PublishedRevision || !Backend.IsValid()) return Build;
    auto Map=[&](const FVector& P,FVector& Nav) {
        const auto M=experiment::NavChartMath::WorldToNav(Chart,FSphericalDataMapper::Meters(P));
        if (!M) return false;
        Nav=FSphericalDataMapper::Centimeters(*M);
        return true;
    };
    FVector Start,Goal;
    if (!Map(StartFeetWorld,Start) || !Map(GoalFeetWorld,Goal)) return ESphericalNavResult::InvalidGeometry;
    for (const auto& Box:Dirty)
        if (Box.IsInsideOrOn(Start) || Box.IsInsideOrOn(Goal)) return ESphericalNavResult::PendingBuild;
    const FVector Extent(Backend->AgentRadius,Backend->AgentRadius,Config->MaximumStepCm+20);
    FNavLocation A,B;
    if (!Backend->ProjectPoint(Start,A,Extent) || !Backend->ProjectPoint(Goal,B,Extent))
        return ESphericalNavResult::NoPath;
    auto* System=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!System) return ESphericalNavResult::InvalidBinding;
    FPathFindingQuery Query(this,*Backend.Get(),A.Location,B.Location);
    Query.SetAllowPartialPaths(false);
    auto Result=System->FindPathSync(Backend->GetConfig(),Query);
    if (!Result.IsSuccessful() || !Result.Path || !Result.Path->IsValid() || Result.Path->IsPartial())
        return Dirty.IsEmpty()?ESphericalNavResult::NoPath:ESphericalNavResult::PendingBuild;
    Result.Path->EnableRecalculationOnInvalidation(false);
    if (RouteCrossesDirty(*Result.Path)) return ESphericalNavResult::PendingBuild;
    auto World=MakeShared<FNavigationPath,ESPMode::ThreadSafe>();
    if (!ProjectWorldRoute(*Result.Path,*World,MovingAgent)) return ESphericalNavResult::NoPath;
    const double EndpointTolerance=Config->AgentRadiusCm+Config->MaximumChartErrorCm;
    if (!World->GetEndLocation().Equals(GoalFeetWorld,EndpointTolerance) ||
        FVector::Dist(World->GetEndLocation(),GoalFeetWorld)>EndpointTolerance) return ESphericalNavResult::NoPath;
    uint64 AgentBindingRevision{};
    if (MovingAgent)
        if (const auto* Motion=MovingAgent->FindComponentByClass<USphericalCharacterMovementComponent>())
        {
            const auto Key=Motion->GetMotionKey();
            if (Key.Run==Binding.Run && Key.Entity==Entity && Key.SpatialRevision==Binding.SpatialRevision &&
                Key.RecoveryGeneration==Binding.WorldGeneration) AgentBindingRevision=Key.BindingRevision;
        }
    const uint64 Serial=++NextRoute;
    Routes.Add(Serial,{Result.Path,World,{Entity,EntityGeneration,GoalRevision,GoalFeetWorld},MovingAgent,AgentBindingRevision,PublishedRevision,false});
    Out={Binding,Entity,EntityGeneration,GoalRevision,Serial,PublishedRevision,GoalFeetWorld,World};
    return ESphericalNavResult::Ready;
}

bool USphericalNavigationComponent::IsRouteCurrent(const FSphericalRoute& Route) const
{
    if (Binding!=Route.Binding) return false;
    const auto Build=GetBuildStatus();
    if (Build!=ESphericalNavResult::Ready && Build!=ESphericalNavResult::PendingBuild) return false;
    const auto* R=Routes.Find(Route.Serial);
    return R && R->Goal.Entity==Route.Entity && R->Goal.Generation==Route.EntityGeneration &&
        R->Goal.GoalRevision==Route.GoalRevision && R->Goal.WorldGoal==Route.WorldGoal && R->NavRevision==Route.NavRevision &&
        R->World==Route.WorldPath && R->Native->IsValid() && R->World->IsValid();
}

bool USphericalNavigationComponent::CanAcceptRoute(const FSphericalRoute& Route,const AActor& Agent,uint64 BindingRevision) const
{
    if (!IsRouteCurrent(Route) || !AllowsNavigationMove() || !BindingRevision) return false;
    const auto& Record=Routes.FindChecked(Route.Serial);
    if (Record.Accepted || Record.Agent.Get()!=&Agent || Record.AgentBindingRevision!=BindingRevision) return false;
    if (const auto* Restored=RestoredGoals.Find(Route.Entity); Restored &&
        (Route.EntityGeneration<Restored->Generation ||
        (Route.EntityGeneration==Restored->Generation && Route.GoalRevision<Restored->GoalRevision))) return false;
    const auto* Last=AcceptedOrder.Find(Route.Entity);
    return !Last || Route.EntityGeneration>Last->Generation || (Route.EntityGeneration==Last->Generation &&
        (Route.GoalRevision>Last->GoalRevision || (Route.GoalRevision==Last->GoalRevision && Route.Serial>Last->Serial)));
}

bool USphericalNavigationComponent::AcceptRouteIntent(const FSphericalRoute& Route,const AActor& Agent,uint64 BindingRevision)
{
    if (!CanAcceptRoute(Route,Agent,BindingRevision)) return false;
    auto& Record=Routes.FindChecked(Route.Serial);
    for (const auto& Pair:Routes)
        if (Pair.Value.Accepted && Pair.Value.Goal.Entity==Route.Entity) return false;
    Record.Accepted=true;
    AcceptedOrder.Add(Route.Entity,{Route.EntityGeneration,Route.GoalRevision,Route.Serial});
    RestoredGoals.Remove(Route.Entity);
    return true;
}

void USphericalNavigationComponent::ReleaseRoute(const FSphericalRoute& Route)
{
    if (Binding!=Route.Binding) return;
    if (auto* R=Routes.Find(Route.Serial); R && R->World==Route.WorldPath) Routes.Remove(Route.Serial);
}

bool USphericalNavigationComponent::MatchesObstacle(uint64 Entity,uint64 Generation,uint64 GeometryRevision,uint64 PoseRevision) const
{
    return MatchesCommittedObstacle(Entity,Generation,GeometryRevision,PoseRevision) &&
        Obstacles.FindChecked(Entity).Original.IsValid();
}

bool USphericalNavigationComponent::MatchesCommittedObstacle(uint64 Entity,uint64 Generation,uint64 GeometryRevision,uint64 PoseRevision) const
{
    const FSource* S=Obstacles.Find(Entity);
    return IsBound() && S && S->Present && S->Proxy.IsValid() && S->Generation==Generation &&
        S->GeometryRevision==GeometryRevision && S->PoseRevision==PoseRevision;
}

bool USphericalNavigationComponent::ApplyGeometry(const FSphericalNavBinding& Expected,
    TConstArrayView<FSphericalObstacleUpdate> Updates)
{
    if (Checkpoint.IsFrozen() || Checkpoint.IsRecovering() ||
        (SpatialRoot.IsValid() && SpatialRoot->GetCheckpointParticipant().IsCaptureFrozen())) return false;
    return ApplyGeometryInternal(Expected,Updates);
}

bool USphericalNavigationComponent::ApplyGeometryInternal(const FSphericalNavBinding& Expected,
    TConstArrayView<FSphericalObstacleUpdate> Updates)
{
    if (!IsInGameThread() || !IsBound() || Binding!=Expected || !Backend.IsValid() || Updates.IsEmpty() ||
        !BoundsVolume.IsValid() || Status==ESphericalNavResult::InvalidGeometry) return false;
    auto* System=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!System) return false;
    const FBox DomainBounds=BoundsVolume->GetComponentsBoundingBox(true);
    TSet<uint64> Ids;
    TSet<UPrimitiveComponent*> Sources;
    TArray<TSharedPtr<const FSphericalNavGeometry>> Snapshots;
    for (const auto& Change:Updates)
    {
        if (!Change.Entity || !Change.Generation || !Change.GeometryRevision || Ids.Contains(Change.Entity)) return false;
        Ids.Add(Change.Entity);
        const auto* Old=Obstacles.Find(Change.Entity);
        if (Old && (Change.Generation<Old->Generation || (Change.Generation==Old->Generation &&
            (Change.GeometryRevision<Old->GeometryRevision || Change.PoseRevision<Old->PoseRevision)))) return false;
        if (!Change.Source)
        {
            if (!Old || !Old->Proxy.IsValid() || Old->Generation!=Change.Generation ||
                !Change.WorldVertices.IsEmpty() || !Change.Indices.IsEmpty()) return false;
            Snapshots.Add(nullptr);
            continue;
        }
        if (!IsValid(Change.Source) || !Change.Source->IsRegistered() || Change.Source->GetWorld()!=GetWorld() ||
            !Change.Source->IsQueryCollisionEnabled() || Change.Source->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block ||
            Sources.Contains(Change.Source)) return false;
        for (const auto& S:Baseline) if (S.Original.Get()==Change.Source) return false;
        for (const auto& Pair:Obstacles)
            if (Pair.Key!=Change.Entity && Pair.Value.Original.Get()==Change.Source) return false;
        if (Old && Old->Generation==Change.Generation && Old->GeometryRevision==Change.GeometryRevision &&
            Old->PoseRevision==Change.PoseRevision) return false;
        Sources.Add(Change.Source);
        auto Snapshot=Change.WorldVertices.IsEmpty() && Change.Indices.IsEmpty() ?
            FSphericalNavGeometry::FromCollision(*Change.Source,Chart,Config->MaximumChartErrorCm) :
            FSphericalNavGeometry::FromTriangles(Change.WorldVertices,Change.Indices,Chart,Config->MaximumChartErrorCm);
        if (!Snapshot || !DomainBounds.IsInsideOrOn(Snapshot->Bounds.Min) || !DomainBounds.IsInsideOrOn(Snapshot->Bounds.Max))
            return false;
        Snapshots.Add(MoveTemp(Snapshot));
    }
    for (int32 I=0; I<Updates.Num(); ++I)
    {
        const auto& Change=Updates[I];
        auto& Slot=Obstacles.FindOrAdd(Change.Entity);
        if (Slot.Proxy.IsValid()) Dirty.Add(Slot.Proxy->GetNavigationBounds().ExpandBy(Backend->AgentRadius));
        Withdraw(Slot);
        if (Snapshots[I])
        {
            Dirty.Add(Snapshots[I]->Bounds.ExpandBy(Backend->AgentRadius));
            Slot=Install(*Change.Source,MoveTemp(Snapshots[I]));
        }
        Slot.Generation=Change.Generation;
        Slot.GeometryRevision=Change.GeometryRevision;
        Slot.PoseRevision=Change.PoseRevision;
    }
    Status=ESphericalNavResult::PendingBuild;
    DirtyFrame=GFrameCounter;
    GenerationFinished=false;
    System->AddDirtyAreas(Dirty,ENavigationDirtyFlag::All,TEXT("Spherical geometry committed"));
    TArray<FNavPathSharedPtr> ToInvalidate;
    for (auto It=Routes.CreateIterator(); It; ++It)
        if (RouteCrossesDirty(*It.Value().Native)) { ToInvalidate.Add(It.Value().World); It.RemoveCurrent(); }
    for (const auto& Path:ToInvalidate) Path->Invalidate();
    return true;
}
