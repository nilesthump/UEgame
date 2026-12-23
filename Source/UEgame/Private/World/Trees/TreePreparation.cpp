#include "World/Trees/PreparedTreeTransaction.h"
#include "World/Trees/TreeDataMapper.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeMotionQuery.h"

FPreparedTreeTransaction::FPreparedTreeTransaction(UTreeWorldComponent& Owner,
    experiment::material::EnvironmentParticipant& Participant,const FCombatEnvironmentSpan& In,FTransactionKey Id)
    : World(Owner),Environment(Participant),Input(In),Key(Id)
{
    Geometry.key=Id;
    if (Input.Cut)
    {
        WeaponRevision=Input.Cut->Revision;
        Action=Input.Cut->Action;
    }
}

bool FPreparedTreeTransaction::MapRegions(const FSource& Source,const FTarget& Target)
{
    const auto& Original=Source.Tree->CaptureMaterial();
    const auto& Regions=Target.Body->CaptureRegions();
    for (int32 I=0;I<Regions.Num();++I)
    {
        const int32 Parent=Target.bGeometry ?
            FTreeDataMapper::SourceIndex(Original.Wood,Target.Material.Wood.solid[I]) : I;
        if (!Original.RegionIds.IsValidIndex(Parent)) return false;
        auto& Map=Mappings.emplace_back();
        const auto& Region=Regions[I];
        for (auto P:Region.LocalCm)
        {
            experiment::material::PointCm Point{P.X,P.Y,P.Z};
            Map.Vertices.push_back({Point,Point});
        }
        for (int32 T=0;T<Region.Indices.Num();T+=3)
            Map.Triangles.push_back({uint32(Region.Indices[T]),uint32(Region.Indices[T+1]),uint32(Region.Indices[T+2])});
        Retained.push_back({Source.Key,Target.Material.Key,Original.Wood.lineage,Original.RegionIds[Parent],
            Region.Region,Map.Vertices,Map.Triangles});
    }
    return true;
}

bool FPreparedTreeTransaction::StageTargets(const FSource& Source,const FTreeMotionSample& Path,
    experiment::TreeCutPlan& Plan)
{
    const auto& Wood=Source.Tree->CaptureMaterial().Wood;
    const bool bChanged=Source.bReplace || Path.TravelCm>0;
    const bool bSplit=Plan.decision==experiment::TreeCutDecision::Severed;
    StageAudio(Source,Path,Plan);
    if (bChanged)
        Geometry.changes.push_back({Source.Key,{},FTreeDataMapper::Bounds(Source.Body->CollisionSnapshot().Hulls,Path.Begin),{}});
    for (size_t I=0;I<FMath::Max<size_t>(1,Plan.result.size());++I)
    {
        const bool bSpawn=Source.bRetire || I>0;
        auto* Tree=bSpawn ? World.SpawnMaterial(Path.End) : Source.Tree;
        if (!Tree) return false;
        auto& Target=Targets.AddDefaulted_GetRef();
        Target.Tree=Tree;
        Target.Motion=Path.Next;
        Target.Pose=Path.End;
        Target.Body=Source.Body;
        Target.bGeometry=Source.bReplace;
        Target.Material.Key=Source.Key;
        auto& NewKey=Target.Material.Key;
        if (bSpawn)
        {
            const auto Id=World.ReserveMaterial();
            if (!Id || World.FindMaterialActor(Id) ||
                Targets.ContainsByPredicate([&](const FTarget& Other){return Other.Material.Key.entity==Id;})) return false;
            NewKey={Id,1,1,1};
        }
        else
        {
            if (Source.bReplace && !++NewKey.geometryRevision) return false;
            if (Path.TravelCm>0 && !++NewKey.poseRevision) return false;
        }
        if (bSplit)
        {
            Target.Motion={};
            if (Source.bRetire)
                Target.Motion={ETreeMotion::Separate,ETreeBlock::None,
                    Path.End.GetUnitAxis(EAxis::Z)*(I==0 ? -1. : 1.),World.Settings->SeparationCm,0};
            else if (I>0)
            {
                const auto Up=(Path.End.GetLocation()-World.Center).GetSafeNormal();
                const auto Direction=experiment::TreeCutRules::FallDirection(
                    FTreeDataMapper::Value(Input.SwordEnd.B-Input.SwordStart.B),
                    FTreeDataMapper::Value(Input.LockedForward),FTreeDataMapper::Value(Up));
                if (!Direction) return false;
                Target.Motion={ETreeMotion::Fall,ETreeBlock::None,FTreeDataMapper::Vector(*Direction),UE_DOUBLE_PI/2,0};
            }
        }
        if (Source.bReplace)
        {
            Target.Material.Wood=MoveTemp(Plan.result[I]);
            if (Target.Material.Wood.lineage!=Wood.lineage) return false;
            for (size_t R=0;R<Target.Material.Wood.solid.size();++R)
                Target.Material.RegionIds.Add(++World.NextRegion);
            Target.Body=World.Stage(*Tree,Target.Material);
            if (!Target.Body) return false;
        }
        if (bChanged)
        {
            if (!MapRegions(Source,Target)) return false;
            Geometry.changes.push_back({{},NewKey,{},FTreeDataMapper::Bounds(Target.Body->CollisionSnapshot().Hulls,Path.End)});
        }
    }
    return true;
}

TOptional<double> FPreparedTreeTransaction::Prepare(const FTreeMotionSpan& Motion,const FTreeEnvironmentRequest& Request)
{
    using namespace experiment;
    const double Minimum=World.Settings->MinimumBridgeCm2/1.e4;
    auto* BurnVolumes=Request.BurnVolumes;
    if (BurnVolumes) BurnVolumes->Reset();
    TArray<TreeCutPlan> Plans;
    double Fraction=1;
    int32 Burns=0;
    for (int32 I=0;I<World.Forest.Num();++I)
    {
        const auto& Path=Motion.Trees[I];
        auto* Tree=World.Forest[I].Get();
        const auto& State=Tree->CaptureMaterial();
        const bool bSupported=FTreeMotionQuery::CheckSupportChange(*Tree->Geometry(),Input.Bodies);
        auto& Plan=Plans.AddDefaulted_GetRef();
        Plan.decision=TreeCutDecision::Clear;
        const auto* Change=Request.Burn.FindByPredicate([&](const FTreeShapeChange& C){return C.Key==Path.Key;});
        std::optional<TreeMaterial> Thinner;
        if (Change)
        {
            ++Burns;
            Thinner=TreeCutRules::Thin(State.Wood,Change->Scale,Minimum,bSupported);
            if (!Thinner) return {};
            if (Thinner->outline==State.Wood.outline) Thinner.reset();
            if (Thinner && BurnVolumes)
            {
                const int32 Offset=BurnVolumes->Num();
                for (auto Id:State.RegionIds) BurnVolumes->Add({State.Wood.lineage,Id,0.});
                for (const auto& Part:Thinner->solid)
                {
                    const int32 Parent=FTreeDataMapper::SourceIndex(State.Wood,Part);
                    if (Parent==INDEX_NONE) return {};
                    (*BurnVolumes)[Offset+Parent].VolumeCm3+=TreeCutGeometry::Volume(Part)*1.e6;
                }
            }
        }
        const auto& Wood=Thinner ? *Thinner : State.Wood;
        if (Input.Cut && Input.Seconds>0)
        {
            if (auto Stroke=FTreeDataMapper::Stroke(Input,Path,Wood))
            {
                std::vector<TreeAllowance> Prior;
                for (const auto& Opening:Wood.cuts)
                {
                    double Used=Input.Cut->UsedDepth(Wood.lineage,Opening.id);
                    for (const auto& D:Budget)
                        if (D.materialLineage==Wood.lineage && D.cutId==Opening.id) Used+=D.additionalDepthCm;
                    Prior.push_back({Opening.id,Used/100.});
                }
                Plan=TreeCutRules::Plan(Wood,{MoveTemp(*Stroke),Prior,++World.NextCut,
                    Input.Cut->LimitCm/100.,Minimum,bSupported});
                if (Plan.decision==TreeCutDecision::Unresolved) return 0.;
                Fraction=FMath::Min(Fraction,Plan.fraction);
                for (auto Charge:Plan.charged)
                {
                    auto Existing=std::find_if(Budget.begin(),Budget.end(),[&](const auto& D){
                        return D.materialLineage==Wood.lineage && D.cutId==Charge.cut;
                    });
                    const auto Remaining=Input.Cut->LimitCm-Input.Cut->UsedDepth(Wood.lineage,Charge.cut);
                    if (Existing!=Budget.end())
                        Existing->additionalDepthCm=FMath::Min(Remaining,Existing->additionalDepthCm+Charge.used*100.);
                    else Budget.push_back({Action.source.entity,Action.source.generation,Action.serial,WeaponRevision,
                        Wood.lineage,Charge.cut,FMath::Min(Remaining,Charge.used*100.)});
                }
            }
        }
        if (Plan.result.empty() && Thinner) Plan.result.push_back(MoveTemp(*Thinner));
        const bool bRetire=Plan.decision==TreeCutDecision::Severed && State.Wood.kind==TimberKind::Log;
        Sources.Add({Tree,Tree->Geometry(),Path.Key,Path.Begin,!Plan.result.empty(),bRetire});
    }
    if (Burns!=Request.Burn.Num()) return {};
    if (Fraction<1)
    {
        const auto Duration=Input.Seconds*Fraction;
        return Duration<Input.Seconds && Duration>1.e-9 ? Duration : 0.;
    }
    for (int32 I=0;I<Plans.Num();++I)
        if (!StageTargets(Sources[I],Motion.Trees[I],Plans[I]))
            return Budget.empty() ? TOptional<double>{} : TOptional<double>{0.};
    const FTransfer Transfer{Key,Request.Revision,Retained,Budget,Request.PendingPatch};
    if (Input.Cut) Input.Cut->Entries.reserve(Input.Cut->Entries.size()+Budget.size());
    World.Forest.Reserve(Targets.Num());
    World.Retired.Reserve(World.Retired.Num()+Sources.Num());
    if (!Environment.PrepareMaterialTransfer(Transfer)) return {};
    Receipt=MakeUnique<FCommit>(Transfer,MoveTemp(Geometry));
    return Input.Seconds;
}
