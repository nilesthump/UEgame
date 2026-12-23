#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeMotionComponent.h"
#include "World/Trees/TreeMotionQuery.h"
#include "World/Trees/TreeDataMapper.h"
#include "World/Trees/TreeCheckpointParticipant.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "Engine/World.h"

UTreeWorldComponent::UTreeWorldComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
}

void UTreeWorldComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearForest();
    Super::EndPlay(Reason);
}

void UTreeWorldComponent::ClearForest()
{
    if (bBarrier) return;
    DiscardPendingAudio();
    bReady=false;
    AbortPreparedStep();
    TGuardValue<bool> Guard(bBarrier,true);
    for (auto Actor:Forest)
        if (IsValid(Actor)) { Actor->ResetForRun(); Actor->Destroy(); }
    Forest.Reset();
    Retired.Reset();
    Navigation.Reset();
    Reserve=nullptr;
    LastPrefix.reset();
    bFrozen=false;
    if (Checkpoint) Checkpoint->ResetForRun();
    Settings=nullptr;
    DriverEpoch=DriverGeneration=RunId=RecoveryId=0;
    NextRegion=NextCut=Serial=Revision=0;
}

ATreeMaterialActor* UTreeWorldComponent::SpawnMaterial(const FTransform& Pose)
{
    if (!Pose.IsValid() || !Pose.GetScale3D().Equals(FVector::OneVector)) return nullptr;
    FActorSpawnParameters Params;
    Params.Owner=GetOwner();
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.ObjectFlags|=RF_Transient;
    auto* Tree=GetWorld()->SpawnActor<ATreeMaterialActor>(ATreeMaterialActor::StaticClass(),Pose,Params);
    if (Tree) NewActors.Add(Tree);
    return Tree;
}

UTreeGeometryComponent* UTreeWorldComponent::Stage(ATreeMaterialActor& Actor,const FTreeMaterialState& State)
{
    auto* Candidate=NewObject<UTreeGeometryComponent>(&Actor);
    Staged.Add(Candidate);
    Candidate->SetupAttachment(Actor.GetRootComponent());
    return Candidate->StageGeometry(State,*Settings) ? Candidate : nullptr;
}

bool UTreeWorldComponent::ResetForest(uint64 Run,uint64 Recovery,FVector SphereCenterCm,double SphereRadiusCm,
    const UTreeGeometryConfig& Config,TConstArrayView<FTransform> BaseTransforms,
    TFunction<uint64()> ReserveTree,USphericalNavigationComponent* Nav)
{
    if (!IsInGameThread() || !GetWorld() || bBarrier || bFrozen || !Run || SphereCenterCm.ContainsNaN() ||
        !FMath::IsFinite(SphereRadiusCm) || SphereRadiusCm<=0 || BaseTransforms.IsEmpty() ||
        !ReserveTree || !Config.ValidateConfig() ||
        (Nav && (!IsValid(Nav) || Nav->GetBinding().Run!=Run || Nav->GetBinding().WorldGeneration!=Recovery))) return false;
    ClearForest();
    RunId=Run;
    RecoveryId=Recovery;
    Settings=&Config;
    Center=SphereCenterCm;
    Radius=SphereRadiusCm;
    Reserve=MoveTemp(ReserveTree);
    Navigation=Nav;
    TSet<uint64> Assigned;
    for (const auto& Pose:BaseTransforms)
    {
        const auto Id=Reserve();
        auto Stock=FTreeDataMapper::Initial(Config,Id);
        auto* Tree=SpawnMaterial(Pose);
        if (!Stock || !Tree || Assigned.Contains(Id) || Pose.GetUnitAxis(EAxis::Z).Dot(
            (Pose.GetLocation()-Center).GetSafeNormal())<.9999)
        {
            ClearForest();
            return false;
        }
        Assigned.Add(Id);
        FTreeMaterialState State{{Id,1,1,1},MoveTemp(*Stock),{++NextRegion}};
        auto* Body=Stage(*Tree,State);
        if (!Body || !Body->ActivatePreparedGeometry(true))
        {
            ClearForest();
            return false;
        }
        Tree->ApplyPreparedMaterial(MoveTemp(State),Body);
    }
    Forest=MoveTemp(NewActors);
    Staged.Reset();
    Revision=1;
    bReady=PublishInitialObstacles();
    if (!bReady) ClearForest();
    return bReady;
}

bool UTreeWorldComponent::PublishInitialObstacles()
{
    if (!Navigation.IsValid()) return !Navigation.IsStale();
    TArray<FSphericalObstacleUpdate> Updates;
    for (const auto Tree:Forest)
        if (!Tree->Geometry()->ExportObstacle(Tree->CaptureMaterial().Key,Updates.AddDefaulted_GetRef())) return false;
    return Navigation->ApplyGeometry(Navigation->GetBinding(),Updates);
}

bool UTreeWorldComponent::IsForestReady() const
{
    return IsInGameThread() && bReady && !bBarrier && !Navigation.IsStale() &&
        IsValid(Settings) && RunId && !Forest.IsEmpty();
}

uint64 UTreeWorldComponent::GetNextTreeEntity() const
{
    uint64 Maximum{};
    for (auto Id:Retired) Maximum=FMath::Max(Maximum,Id);
    for (auto Tree:Forest)
        if (IsValid(Tree)) Maximum=FMath::Max(Maximum,uint64(Tree->CaptureMaterial().Key.entity));
    return Maximum==MAX_uint64 ? 0 : Maximum+1;
}

uint64 UTreeWorldComponent::ReserveMaterial()
{
    // Director owns allocation. Its fresh cursor can lag a restored roster.
    for (int32 I=0;I<=Forest.Num()+Retired.Num();++I)
    {
        const auto Id=Reserve();
        if (!Id || Id==MAX_uint64) return 0;
        if (!Retired.Contains(Id) && !FindMaterialActor(Id)) return Id;
    }
    return 0;
}

double UTreeWorldComponent::GetCutLimitCm() const
{
    return IsValid(Settings) ? Settings->CutLimitCm : 0.;
}

bool UTreeWorldComponent::BindDriver(uint64 Epoch,uint64 Generation)
{
    if (!IsForestReady() || bFrozen || Pending || !Epoch || !Generation || Epoch<DriverEpoch ||
        (Epoch==DriverEpoch && Generation<DriverGeneration)) return false;
    if (Epoch!=DriverEpoch || DriverGeneration!=Generation)
    {
        LastPrefix.reset();
        DiscardPendingAudio();
    }
    DriverEpoch=Epoch;
    DriverGeneration=Generation;
    return true;
}

AActor* UTreeWorldComponent::FindMaterialActor(uint64 Entity) const
{
    if (bBarrier) return nullptr;
    for (auto Tree:Forest)
        if (IsValid(Tree) && Tree->CaptureMaterial().Key.entity==Entity) return Tree.Get();
    return nullptr;
}

bool UTreeWorldComponent::ResolveObstacle(const experiment::material::GeometryKey& Key,
    FSphericalObstacleUpdate& Out) const
{
    const auto* Tree=Cast<ATreeMaterialActor>(FindMaterialActor(Key.entity));
    return Tree && Tree->CaptureMaterial().Key==Key && IsValid(Tree->Geometry()) &&
        Tree->Geometry()->ExportObstacle(Key,Out);
}

bool UTreeWorldComponent::RetireLogs()
{
    if (!IsForestReady() || bFrozen || Pending) return false;
    TGuardValue<bool> Guard(bBarrier,true);
    TArray<FSphericalObstacleUpdate> Withdrawals;
    for (const auto Tree:Forest)
    {
        if (!IsValid(Tree)) return false;
        if (Tree->CaptureMaterial().Wood.kind!=experiment::TimberKind::Log) continue;
        const auto K=Tree->CaptureMaterial().Key;
        Withdrawals.Add({K.entity,K.generation,K.geometryRevision,K.poseRevision,nullptr,{},{}});
    }
    if (Withdrawals.IsEmpty()) return true;
    if (Navigation.IsValid() && !Navigation->ApplyGeometry(Navigation->GetBinding(),Withdrawals)) return false;
    for (const auto& Entry:Withdrawals) Retired.Add(Entry.Entity);
    Forest.RemoveAll([](const TObjectPtr<ATreeMaterialActor>& Tree){
        if (Tree->CaptureMaterial().Wood.kind!=experiment::TimberKind::Log) return false;
        Tree->Destroy();
        return true;
    });
    ++Revision;
    return true;
}

bool UTreeWorldComponent::PrepareMotionSpan(double Seconds,TConstArrayView<FCombatSupportSample> Bodies,
    FTreeMotionSpan& Out) const
{
    Out={};
    if (!IsForestReady() || Pending || (bFrozen && Seconds!=0) || !FMath::IsFinite(Seconds) || Seconds<0) return false;
    for (const auto& Sample:Bodies)
    {
        const auto Valid=[](const FCombatSegment& S){
            return !S.A.ContainsNaN() && !S.B.ContainsNaN() && FMath::IsFinite(S.Radius) && S.Radius>0;
        };
        if (Sample.Key.Run!=RunId || Sample.Key.RecoveryGeneration!=RecoveryId || !Sample.Key.Entity ||
            !Valid(Sample.Begin) || !Valid(Sample.End) || Sample.Support.IsStale()) return false;
    }
    Out.Seconds=Seconds;
    Out.Trees.Reserve(Forest.Num());
    for (const auto Tree:Forest)
        if (!IsValid(Tree) || !Tree->Motion()->PlanMotionSegment(Seconds,*Settings,Center,Radius,Bodies,
            Out.Trees.AddDefaulted_GetRef())) return false;
    // Each individual sweep saw every other body's old pose. Also reject
    // crossings that occur only when both candidates move at the same time.
    TSet<int32> Blocked;
    for (int32 I=0;I<Forest.Num();++I)
    {
        if (!Out.Trees[I].TravelCm) continue;
        for (int32 J=I+1;J<Forest.Num();++J)
            if (Out.Trees[J].TravelCm && FTreeMotionQuery::MayCross(*Forest[I]->Geometry(),Out.Trees[I],
                *Forest[J]->Geometry(),Out.Trees[J],Settings->CollisionToleranceCm))
            {
                Blocked.Add(I);
                Blocked.Add(J);
            }
    }
    for (const auto I:Blocked)
    {
        auto& Sample=Out.Trees[I];
        Sample.Next=Forest[I]->Motion()->CaptureMotion();
        Sample.Next.Block=ETreeBlock::Obstacle;
        Sample.Next.RetrySeconds=Settings->RecheckSeconds;
        Sample.bBlocked=true;
        Sample.TravelCm=0;
        Sample.End=Sample.Begin;
    }
    return true;
}

bool UTreeWorldComponent::PrepareMotionPrefix(const FTreeMotionSpan& Motion,const FCombatEnvironmentSpan& Input) const
{
    if (Motion.Seconds!=Input.Seconds || Motion.Trees.Num()!=Forest.Num()) return false;
    for (int32 I=0;I<Forest.Num();++I)
    {
        const auto& Sample=Motion.Trees[I];
        auto* Tree=Forest[I].Get();
        if (!IsValid(Tree) || Tree->CaptureMaterial().Key!=Sample.Key ||
            !Tree->GetActorTransform().Equals(Sample.Begin) || !Sample.End.IsValid() ||
            !Sample.End.GetScale3D().Equals(FVector::OneVector) || !IsValid(Tree->Geometry()) ||
            (Sample.TravelCm>0 && FTreeMotionQuery::CheckSupportChange(*Tree->Geometry(),Input.Bodies))) return false;
    }
    return true;
}

bool UTreeWorldComponent::QueryWood(const FCombatWoodQuery& Query,TArray<FCombatWoodHit>& Out) const
{
    Out.Reset();
    FTreeMotionSpan Motion;
    if (Query.Run!=RunId || Query.Recovery!=RecoveryId || !(Query.EndMeters>=Query.StartMeters) ||
        !(Query.StartMeters>=0) || !FMath::IsFinite(Query.EndMeters) || !(Query.ToleranceCm>0) ||
        !FMath::IsFinite(Query.ToleranceCm) || !FMath::IsFinite(Query.RadiusCm) || Query.RadiusCm<=0 ||
        !PrepareMotionSpan(Query.Seconds,Query.Bodies,Motion)) return false;
    for (const auto& Sample:Motion.Trees)
        if (!FTreeMotionQuery::Projectile(Query,Sample,Out)) return false;
    return true;
}
