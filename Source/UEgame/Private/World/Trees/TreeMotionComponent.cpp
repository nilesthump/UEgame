#include "World/Trees/TreeMotionComponent.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeMotionQuery.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "Combat/CombatWorldBindings.h"

FTransform FTreeMotionSample::Sample(double Alpha) const
{
    const auto Q=FQuat::Slerp(Begin.GetRotation(),End.GetRotation(),Alpha).GetNormalized();
    const FVector Pivot=FMath::Lerp(Begin.TransformPosition(PivotLocal),End.TransformPosition(PivotLocal),Alpha);
    return FTransform(Q,Pivot-Q.RotateVector(PivotLocal));
}

UTreeMotionComponent::UTreeMotionComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
}

bool UTreeMotionComponent::PlanMotionSegment(double Seconds,const UTreeGeometryConfig& Config,
    FVector CenterCm,double RadiusCm,TConstArrayView<FCombatSupportSample> Bodies,FTreeMotionSample& Out) const
{
    const auto* Tree=Cast<ATreeMaterialActor>(GetOwner());
    if (!Tree || !IsValid(Tree->Geometry())) return false;
    const auto& Material=Tree->CaptureMaterial();
    auto& Body=*Tree->Geometry();
    const auto& Wood=Material.Wood;
    if (Material.Key.geometryRevision!=Body.CollisionSnapshot().Revision || Wood.outline.empty() ||
        !Body.IsQueryCollisionEnabled() || !Body.GetComponentTransform().Equals(Tree->GetActorTransform())) return false;
    Out.Key=Material.Key;
    Out.Begin=Out.End=Tree->GetActorTransform();
    Out.Lineage=Wood.lineage;
    Out.Regions=Body.CaptureRegions();
    Out.bStump=Wood.kind==experiment::TimberKind::Stump;
    Out.bFallen=Wood.kind==experiment::TimberKind::Log;
    const double Radius=FMath::Abs(Wood.outline[0].x)*100.;
    Out.BurnScale=FMath::Clamp(Radius/Config.RadiusCm,0.,1.);
    Out.Next=State;
    Out.bBlocked=State.Block!=ETreeBlock::None;
    Out.bUnresolved=State.Block==ETreeBlock::Unresolved;
    if (!Seconds || State.Mode==ETreeMotion::Stationary || State.Mode==ETreeMotion::Settled) return true;
    if (State.RetrySeconds>Seconds)
    {
        Out.Next.RetrySeconds-=Seconds;
        return true;
    }
    auto Block=[&](ETreeBlock Reason)
    {
        Out.Next=State;
        Out.Next.Block=Reason;
        Out.Next.RetrySeconds=Config.RecheckSeconds;
        Out.bBlocked=true;
        Out.bUnresolved=Reason==ETreeBlock::Unresolved;
        Out.End=Out.Begin;
        Out.TravelCm=0;
        return true;
    };
    if (FTreeMotionQuery::CheckSupportChange(Body,Bodies)) return Block(ETreeBlock::Supporting);
    const double Dt=Seconds-State.RetrySeconds;
    Out.Next.Block=ETreeBlock::None;
    Out.Next.RetrySeconds=0;
    Out.bBlocked=Out.bUnresolved=false;
    if (State.Mode==ETreeMotion::Fall)
    {
        const double Step=FMath::Min(State.Remaining,FMath::DegreesToRadians(Config.FallDegreesPerSecond)*Dt);
        const auto Local=Out.Begin.InverseTransformVectorNoScale(State.Direction);
        // Hinge at the downstream lip. The rest of the cap lifts clear of the stump.
        Out.PivotLocal=FVector(Local.X,Local.Y,0).GetSafeNormal()*(Radius+Config.CollisionToleranceCm*4);
        Out.PivotLocal.Z=Wood.base*100.;
        const auto Axis=FVector::CrossProduct(Out.Begin.GetUnitAxis(EAxis::Z),State.Direction).GetSafeNormal();
        if (Axis.IsNearlyZero()) return Block(ETreeBlock::Unresolved);
        const auto Q=(FQuat(Axis,Step)*Out.Begin.GetRotation()).GetNormalized();
        Out.End=FTransform(Q,Out.Begin.TransformPosition(Out.PivotLocal)-Q.RotateVector(Out.PivotLocal));
        Out.TravelCm=Step*((Wood.top-Wood.base)*100+Radius*2+1);
        Out.Next.Remaining-=Step;
        if (Out.Next.Remaining<=1.e-8) Out.Next.Mode=ETreeMotion::Drop;
    }
    else if (State.Mode==ETreeMotion::Separate)
    {
        Out.TravelCm=FMath::Min(State.Remaining,Config.SeparationCmPerSecond*Dt);
        Out.End.AddToTranslation(Out.TravelCm*State.Direction);
        Out.Next.Remaining-=Out.TravelCm;
        if (Out.Next.Remaining<=1.e-8) Out.Next.Mode=ETreeMotion::Drop;
    }
    else
    {
        const FVector Middle=Out.Begin.TransformPosition(FVector(0,0,(Wood.base+Wood.top)*50));
        const FVector Up=(Middle-CenterCm).GetSafeNormal();
        if (Up.IsNearlyZero()) return Block(ETreeBlock::Unresolved);
        double Clearance=MAX_dbl;
        for (const auto& Hull:Body.CollisionSnapshot().Hulls)
            for (auto Vertex:Hull.LocalCm)
                Clearance=FMath::Min(Clearance,Up.Dot(Out.Begin.TransformPosition(Vertex)-CenterCm)-RadiusCm);
        // A tangent sphere only bounds the search. Settling needs an actual
        // supporting hit on the installed scene at the current radial down.
        constexpr double SurfaceBandCm=20.;
        const auto Step=Config.DropCmPerSecond*Dt;
        const double Margin=Config.CollisionToleranceCm;
        double Distance{};
        if (FTreeMotionQuery::FindSupport(Body,Up,Step+Margin,Distance,Out.SupportPointCm))
        {
            Out.TravelCm=FMath::Max(0.,Distance-Margin);
            Out.Next.Mode=ETreeMotion::Settled;
        }
        else if (Clearance-Step < -SurfaceBandCm) return Block(ETreeBlock::Unresolved);
        else Out.TravelCm=Step;
        Out.End.AddToTranslation(-Up*Out.TravelCm);
    }
    if (Out.TravelCm>0)
    {
        const auto Result=FTreeMotionQuery::CheckSweptMotion(Body,Out,Bodies,Config.CollisionToleranceCm);
        if (Result!=ETreeBlock::None) return Block(Result);
    }
    return true;
}
