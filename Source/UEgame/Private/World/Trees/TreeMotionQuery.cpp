#include "World/Trees/TreeMotionQuery.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeMotionComponent.h"
#include "Combat/CombatWorldBindings.h"
#include "Engine/World.h"

namespace TreeSweep
{
// Outward triangles in material coordinates. The plane test rejects interior
// points only after all faces have been considered. Exterior distances include
// edges and vertices, so a near miss at a cut corner stays a near miss.
double Distance(const FTreeRegionSample& Hull,FVector Point)
{
    double Best=MAX_dbl;
    bool bOutside=false;
    for (int32 I=0;I<Hull.Indices.Num();I+=3)
    {
        const auto A=Hull.LocalCm[Hull.Indices[I]];
        const auto B=Hull.LocalCm[Hull.Indices[I+1]];
        const auto C=Hull.LocalCm[Hull.Indices[I+2]];
        if (FVector::CrossProduct(B-A,C-A).Dot(Point-A)>0)
        {
            bOutside=true;
            Best=FMath::Min(Best,FVector::DistSquared(Point,FMath::ClosestPointOnTriangleToPoint(Point,A,B,C)));
        }
    }
    return bOutside ? FMath::Sqrt(Best) : 0;
}

bool CanTouch(const FTreeRegionSample& Hull,const FTransform& Pose,const FCombatSegment& Capsule,double Extra)
{
    auto A=Pose.InverseTransformPosition(Capsule.A), B=Pose.InverseTransformPosition(Capsule.B);
    const auto Radius=Capsule.Radius+Extra;
    for (int32 I=0;I<Hull.Indices.Num();I+=3)
    {
        const auto O=Hull.LocalCm[Hull.Indices[I]];
        const auto U=Hull.LocalCm[Hull.Indices[I+1]]-O;
        const auto V=Hull.LocalCm[Hull.Indices[I+2]]-O;
        const auto N=FVector::CrossProduct(U,V).GetSafeNormal();
        const auto L=N.Dot(A-O)-Radius, R=N.Dot(B-O)-Radius;
        if (L>0 && R>0) return false;
        if (L>0) A=FMath::Lerp(A,B,L/(L-R));
        else if (R>0) B=FMath::Lerp(B,A,R/(R-L));
    }
    return true;
}
}

bool FTreeMotionQuery::CheckSupportChange(const UTreeGeometryComponent& Body,
    TConstArrayView<FCombatSupportSample> Bodies)
{
    for (const auto& Sample:Bodies)
        if (Sample.Support.Get()==&Body || Sample.Support.IsStale()) return true;
    return false;
}

bool FTreeMotionQuery::FindSupport(UTreeGeometryComponent& Body,FVector Up,double SearchCm,double& DropCm,FVector& PointCm)
{
    FComponentQueryParams Params(SCENE_QUERY_STAT(TreeSupport),Body.GetOwner());
    Params.bFindInitialOverlaps=true;
    TArray<FHitResult> Hits;
    const FVector Origin=Body.GetComponentLocation();
    Body.GetWorld()->ComponentSweepMulti(Hits,&Body,Origin,Origin-Up*SearchCm,Body.GetComponentQuat(),Params);
    DropCm=MAX_dbl;
    for (const auto& Hit:Hits)
    {
        if (!Hit.bBlockingHit || Hit.bStartPenetrating || Hit.ImpactNormal.Dot(Up)<.5 ||
            !IsValid(Hit.GetComponent()) || Hit.GetComponent()->GetCollisionObjectType()!=ECC_WorldStatic) continue;
        if (SearchCm*Hit.Time<DropCm)
        {
            DropCm=SearchCm*Hit.Time;
            PointCm=Hit.ImpactPoint;
        }
    }
    return DropCm<MAX_dbl;
}

bool FTreeMotionQuery::MayCross(const UTreeGeometryComponent& A,const FTreeMotionSample& First,
    const UTreeGeometryComponent& B,const FTreeMotionSample& Second,double ToleranceCm)
{
    if (!A.Bounds.GetBox().ExpandBy(First.TravelCm).Intersect(B.Bounds.GetBox().ExpandBy(Second.TravelCm))) return false;
    // Adjacent children translate outwards along their common axis. The split
    // plane remains separating even at their initially touching end caps.
    if (First.Lineage==Second.Lineage && First.Next.Direction.Dot(Second.Next.Direction)<-.99999)
    {
        const auto* Left=Cast<ATreeMaterialActor>(A.GetOwner());
        const auto* Right=Cast<ATreeMaterialActor>(B.GetOwner());
        if (Left && Right && Left->Motion()->CaptureMotion().Mode==ETreeMotion::Separate &&
            Right->Motion()->CaptureMotion().Mode==ETreeMotion::Separate && First.Begin.Equals(Second.Begin))
        {
            const auto& L=Left->CaptureMaterial().Wood;
            const auto& R=Right->CaptureMaterial().Wood;
            const auto Sign=First.Begin.GetUnitAxis(EAxis::Z).Dot(First.Next.Direction);
            if ((L.top==R.base && Sign<-.99999) || (R.top==L.base && Sign>.99999)) return false;
        }
    }
    auto Separated=[](const FTreeRegionSample& Hull,const FTransform& Pose,
        const FTreeRegionSample& Other,const FTransform& OtherPose,double Margin){
        for (int32 I=0;I<Hull.Indices.Num();I+=3)
        {
            const FVector P=Hull.LocalCm[Hull.Indices[I]];
            const auto N=Pose.TransformVectorNoScale(FVector::CrossProduct(Hull.LocalCm[Hull.Indices[I+1]]-P,
                Hull.LocalCm[Hull.Indices[I+2]]-P).GetSafeNormal());
            const auto Limit=N.Dot(Pose.TransformPosition(P))+Margin;
            bool bClear=true;
            for (auto V:Other.LocalCm)
                if (N.Dot(OtherPose.TransformPosition(V))<=Limit) { bClear=false; break; }
            if (bClear) return true;
        }
        return false;
    };
    for (const auto& U:A.CollisionSnapshot().Hulls)
        for (const auto& V:B.CollisionSnapshot().Hulls)
        {
            auto Contact=[&](auto&& Self,double From,double To)->bool
            {
                const double Mid=(From+To)*.5;
                const auto Left=First.Sample(Mid),Right=Second.Sample(Mid);
                const double Margin=(First.TravelCm+Second.TravelCm)*(To-From)*.5;
                if (Separated(U,Left,V,Right,Margin) || Separated(V,Right,U,Left,Margin)) return false;
                if (Margin<=ToleranceCm || From==Mid || Mid==To) return true;
                return Self(Self,From,Mid) || Self(Self,Mid,To);
            };
            if (Contact(Contact,0.,1.)) return true;
        }
    return false;
}

ETreeBlock FTreeMotionQuery::CheckSweptMotion(UTreeGeometryComponent& Body,const FTreeMotionSample& Path,
    TConstArrayView<FCombatSupportSample> Bodies,double ToleranceCm)
{
    auto* Tree=Cast<ATreeMaterialActor>(Body.GetOwner());
    if (!Tree || !Body.GetWorld() || Body.CollisionSnapshot().Hulls.IsEmpty()) return ETreeBlock::Unresolved;
    for (const auto& Capsule:Bodies)
    {
        const double Bound=Path.TravelCm+Capsule.Begin.TravelBound(Capsule.End);
        for (const auto& Hull:Body.CollisionSnapshot().Hulls)
        {
            auto Check=[&](auto&& Self,double From,double To)->bool
            {
                const double Mid=(From+To)*.5;
                const double Reach=Bound*(To-From)*.5;
                if (!TreeSweep::CanTouch(Hull,Path.Sample(Mid),Capsule.Begin.Lerp(Capsule.End,Mid),Reach)) return false;
                if (Reach<=ToleranceCm || Mid<=From || Mid>=To) return true;
                return Self(Self,From,Mid) || Self(Self,Mid,To);
            };
            if (Check(Check,0.,1.)) return ETreeBlock::Character;
        }
    }
    // Sweep the installed compound body on each arc chord. The maximum offset
    // between a rotating support point and its middle orientation is bounded
    // by half the arc travel. Translation needs just one exact sweep.
    const bool bTurn=!Path.Begin.GetRotation().Equals(Path.End.GetRotation(),1.e-9);
    const double Count=bTurn ? FMath::Max(1.,FMath::CeilToDouble(Path.TravelCm/(2*ToleranceCm))) : 1.;
    if (Count>16384.) return ETreeBlock::Unresolved;
    FComponentQueryParams Params(SCENE_QUERY_STAT(TreeSweep),Tree);
    Params.bFindInitialOverlaps=true;
    Params.bTraceComplex=false;
    TArray<FHitResult> Hits;
    for (int32 I=0;I<int32(Count);++I)
    {
        const auto A=Path.Sample(I/Count);
        const auto B=Path.Sample((I+1)/Count);
        const auto Mid=Path.Sample((I+.5)/Count);
        Hits.Reset();
        Body.GetWorld()->ComponentSweepMulti(Hits,&Body,A.GetLocation(),B.GetLocation(),Mid.GetRotation(),Params);
        for (const auto& Hit:Hits)
        {
            if (!Hit.bBlockingHit) continue;
            const auto* Other=Cast<ATreeMaterialActor>(Hit.GetActor());
            if (Other && Other->CaptureMaterial().Wood.lineage==Path.Lineage)
            {
                const auto& Wood=Other->CaptureMaterial().Wood;
                const auto& This=Tree->CaptureMaterial().Wood;
                const auto Mode=Tree->Motion()->CaptureMotion().Mode;
                if ((Mode==ETreeMotion::Fall && Wood.kind==experiment::TimberKind::Stump && Wood.top==This.base) ||
                    (Mode==ETreeMotion::Separate && (Wood.top==This.base || Wood.base==This.top) &&
                     !Hit.bStartPenetrating && Hit.Time==0)) continue;
            }
            return ETreeBlock::Obstacle;
        }
    }
    return ETreeBlock::None;
}

bool FTreeMotionQuery::Projectile(const FCombatWoodQuery& Query,const FTreeMotionSample& Path,
    TArray<FCombatWoodHit>& Out)
{
    const double Length=Query.EndMeters-Query.StartMeters;
    const auto Bound=Length*100+Path.TravelCm;
    for (const auto& Region:Path.Regions)
    {
        // The distance function is Lipschitz in projectile plus vertex travel.
        // Subdivide only intervals whose closed envelope can actually intersect.
        bool bValid=true;
        auto Contact=[&](auto&& Self,double A,double B)->TOptional<double>
        {
            const double Mid=(A+B)*.5;
            auto Point=[&](double T)->double
            {
                const auto P=experiment::LatitudeTrajectory::SampleAtDistance(Query.Launch,
                    FMath::Lerp(Query.StartMeters,Query.EndMeters,T));
                if (!P) { bValid=false; return MAX_dbl; }
                const auto V=P->positionMeters;
                return TreeSweep::Distance(Region,Path.Sample(T).InverseTransformPosition(
                    FVector(V.x,V.y,V.z)*100))-Query.RadiusCm;
            };
            if (Point(A)<=0) return A;
            const auto D=Point(Mid);
            if (D>(B-A)*Bound*.5 || !bValid) return {};
            if ((B-A)*Bound<=Query.ToleranceCm || A==Mid || B==Mid)
            {
                if (D<=0) return Mid;
                if (Point(B)<=0) return B;
                return {};
            }
            if (auto Earlier=Self(Self,A,Mid)) return Earlier;
            return Self(Self,Mid,B);
        };
        auto First=Contact(Contact,0.,1.);
        if (!bValid) return false;
        if (First) Out.Add({Path.Key,Region.Region,FMath::Lerp(Query.StartMeters,Query.EndMeters,*First)});
    }
    return true;
}
