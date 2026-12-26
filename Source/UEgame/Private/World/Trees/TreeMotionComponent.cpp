#include "World/Trees/TreeMotionComponent.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeMotionQuery.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "World/Trees/TreeWorldComponent.h"
#include "Combat/CombatWorldBindings.h"

namespace
{
constexpr double SurfaceBandCm=20.;

const ATreeMaterialActor* FindFallStump(const ATreeMaterialActor& Tree)
{
    const auto& Material=Tree.CaptureMaterial();
    const TInlineComponentArray<UTreeWorldComponent*> Forests(Tree.GetOwner());
    for (const auto* Forest:Forests)
        if (IsValid(Forest) && Forest->FindMaterialActor(Material.Key.entity)==&Tree)
            return Cast<ATreeMaterialActor>(Forest->FindMaterialActor(Material.Wood.lineage));
    return nullptr;
}

double FallPivotCm(const UTreeGeometryConfig& Config,double SphereCm,double BaseCm,double HalfLengthCm,
    const FVector& RootFromCenter,const FVector& LipAxis)
{
    // The drop follows the radius through the horizontal log's midpoint.
    // Keep its near end beyond the original stump even if either has burned thinner.
    const double Lip=Config.RadiusCm+4.*Config.CollisionToleranceCm;
    // A slightly tilted trunk can add to the inward drift or reverse it.
    const double Along=RootFromCenter.Dot(LipAxis);
    const double Offset=Along+Lip+HalfLengthCm;
    if (Offset<=0.) return Lip;
    const double Ground=SphereCm-SurfaceBandCm;
    // No finite offset can give this clearance on a very small sphere.
    // Keep the ordinary hinge and let the installed bodies block the drop.
    if (Ground<=Offset) return Lip;
    const double Depth=FMath::Sqrt((Ground-Offset)*(Ground+Offset));
    if (Depth<=Offset) return Lip;
    // At the inner edge of the surface band, require a slope of at least
    // Offset/Depth. Solve (Along+P+HalfLengthCm)/(RootDepth+BaseCm+P)
    // >= Offset/Depth for the fixed hinge P, allowing for surface relief.
    const double RootDepth=(RootFromCenter-LipAxis*Along).Size()+SurfaceBandCm;
    const double Extra=Offset*((RootDepth-Depth)+BaseCm+Lip)/(Depth-Offset);
    return Lip+FMath::Max(0.,Extra);
}
}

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
    // A retry that ends exactly at this boundary leaves no motion interval.
    // Intervals are differences of world timestamps. Allow a picosecond
    // for cancellation there and in the countdown (0.15 minus 3 x 0.05).
    // Do not turn that residue into a new pose or clear a genuine blocker.
    const double WaitLeft=State.RetrySeconds-Seconds;
    constexpr double Roundoff=1.e-12;
    if (State.RetrySeconds>0. && WaitLeft>=-Roundoff)
    {
        Out.Next.RetrySeconds=WaitLeft>Roundoff ? WaitLeft : 0.;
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
        // The moving trunk can parallel and then pass the locked direction
        // before 90 degrees. The stump retains the original material frame.
        const auto* Stump=FindFallStump(*Tree);
        if (!IsValid(Stump) || Stump->CaptureMaterial().Wood.kind!=experiment::TimberKind::Stump)
            return Block(ETreeBlock::Unresolved);
        const auto& Site=Stump->GetActorTransform();
        const auto Local=Site.InverseTransformVectorNoScale(State.Direction);
        const auto LipAxis=FVector(Local.X,Local.Y,0).GetSafeNormal();
        if (LipAxis.IsNearlyZero()) return Block(ETreeBlock::Unresolved);
        const double BaseCm=Wood.base*100.;
        const auto Root=Site.InverseTransformVectorNoScale(Site.GetLocation()-CenterCm);
        Out.PivotLocal=LipAxis*FallPivotCm(Config,RadiusCm,BaseCm,(Wood.top-Wood.base)*50.,Root,LipAxis);
        Out.PivotLocal.Z=BaseCm;
        const auto LocalAxis=FVector::CrossProduct(FVector::UpVector,LipAxis);
        const auto Axis=Out.Begin.TransformVectorNoScale(LocalAxis);
        const auto Q=(FQuat(Axis,Step)*Out.Begin.GetRotation()).GetNormalized();
        Out.End=FTransform(Q,Out.Begin.TransformPosition(Out.PivotLocal)-Q.RotateVector(Out.PivotLocal));
        // Cooking can shift or merge vertices. Bound both the source regions
        // used by contacts/projectiles and the actual Chaos collision hulls.
        double ReachSquared=0.;
        auto IncludeReach=[&](TConstArrayView<FTreeRegionSample> Regions){
            for (const auto& Region:Regions)
                for (const auto& Vertex:Region.LocalCm)
                {
                    // The real path rotates around the hinge. ComponentSweepMulti
                    // fixes the midpoint rotation relative to the moving origin.
                    const auto HingeArm=FVector::CrossProduct(Vertex-Out.PivotLocal,LocalAxis);
                    const auto OriginArm=FVector::CrossProduct(Vertex,LocalAxis);
                    ReachSquared=FMath::Max3(ReachSquared,HingeArm.SizeSquared(),OriginArm.SizeSquared());
                }
        };
        IncludeReach(Out.Regions);
        IncludeReach(Body.CollisionSnapshot().Hulls);
        if (!(ReachSquared>0.) || !FMath::IsFinite(ReachSquared)) return Block(ETreeBlock::Unresolved);
        // Sample uses Slerp, which normalizes a linear blend for small turns.
        // Its peak angular speed at alpha=.5 also bounds constant-speed Slerp.
        const double AngularBound=4.*FMath::Tan(Step*.25);
        // For a chord of width h put d=AngularBound*h/2. At normalized distance
        // x in [0,1] from its midpoint, fixing the orientation costs <= d*x*Reach.
        // Both blends have |angle''| <= AngularBound^2, so the origin's chord
        // error is <= d^2*(1-x^2)*Orbit, with Orbit (origin to hinge) <= 2*Reach.
        // CheckSweptMotion gives d <= tolerance/Reach, so the chord error costs
        // <= d*(1-x)*4*tolerance. The floor keeps the combined error <= d*Reach.
        const double Reach=FMath::Max(FMath::Sqrt(ReachSquared),4.*Config.CollisionToleranceCm);
        Out.TravelCm=AngularBound*Reach;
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
