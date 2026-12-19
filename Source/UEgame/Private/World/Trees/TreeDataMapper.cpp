#include "World/Trees/TreeDataMapper.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "Combat/CombatWorldBindings.h"

std::optional<experiment::TreeMaterial> FTreeDataMapper::Initial(const UTreeGeometryConfig& Config,uint64 Lineage)
{
    experiment::TreePolygon Outline;
    for (int32 I=0;I<Config.Sides;++I)
    {
        const double Angle=2*UE_DOUBLE_PI*I/Config.Sides;
        Outline.push_back({FMath::Cos(Angle)*Config.RadiusCm/100.,FMath::Sin(Angle)*Config.RadiusCm/100.,0.});
    }
    return experiment::TreeCutGeometry::Prism(Lineage,MoveTemp(Outline),0,Config.HeightCm/100.);
}

TOptional<experiment::TreeStroke> FTreeDataMapper::Stroke(const FCombatEnvironmentSpan& Input,
    const FTreeMotionSample& Motion,const experiment::TreeMaterial& Wood)
{
    const FVector A=Motion.Begin.InverseTransformPosition(Input.SwordStart.A);
    const FVector B=Motion.Begin.InverseTransformPosition(Input.SwordStart.B);
    const FVector C=Motion.End.InverseTransformPosition(Input.SwordEnd.A);
    const FVector D=Motion.End.InverseTransformPosition(Input.SwordEnd.B);
    FVector OnBlade,OnAxis;
    FMath::SegmentDistToSegmentSafe(A,B,FVector(0,0,100*Wood.base),FVector(0,0,100*Wood.top),OnBlade,OnAxis);
    const double R=Input.SwordStart.Radius;
    const double MaxTravel=FMath::Max((C-A).Size(),(D-B).Size())+Motion.TravelCm;
    if (FVector::Dist(OnBlade,OnAxis)>FMath::Abs(Wood.outline[0].x)*100+R+MaxTravel) return {};
    const auto Blade=(B-A+D-C).GetSafeNormal();
    const auto Fraction=FMath::Clamp((B-A).Dot(OnBlade-A)/(B-A).SizeSquared(),0.,1.);
    const auto From=FMath::Lerp(A,B,Fraction);
    const auto To=FMath::Lerp(C,D,Fraction);
    // Resolve the cutting front at the closest point on the finite blade,
    // in the moving material frame. A purely axial thrust uses a square tip.
    FVector Travel=FVector::VectorPlaneProject(To-From,Blade).GetSafeNormal();
    FVector Side=FVector::CrossProduct(Blade,Travel).GetSafeNormal(),Along=Blade;
    double UMin,Umax;
    if (Travel.IsNearlyZero())
    {
        Travel=(To-From).GetSafeNormal();
        if (Travel.IsNearlyZero()) return {};
        Travel.FindBestAxisVectors(Along,Side);
        UMin=Along.Dot(From)-R;
        Umax=Along.Dot(From)+R;
    }
    else
    {
        UMin=FMath::Min(Along.Dot(A),Along.Dot(C))-R;
        Umax=FMath::Max(Along.Dot(B),Along.Dot(D))+R;
    }
    const double Start=Travel.Dot(From)+R, End=Travel.Dot(To)+R;
    if (!(End-Start>1.e-6)) return {};
    const double Offset=Side.Dot(From);
    experiment::TreeStroke Result;
    Result.sides={{Value(Side),(Offset+R)/100.},{Value(-Side),(R-Offset)/100.},
                  {Value(Along),Umax/100.},{Value(-Along),-UMin/100.}};
    Result.begin=Start/100.;
    Result.end=End/100.;
    Result.travel=Value(Travel);
    Result.trailing=R*2/100.;
    Result.vertical=Input.bVertical;
    return Result;
}

experiment::material::BoundsCm FTreeDataMapper::Bounds(TConstArrayView<FTreeRegionSample> Regions,const FTransform& Pose)
{
    FBox Box(ForceInit);
    for (const auto& Region:Regions)
        for (auto P:Region.LocalCm) Box+=Pose.TransformPosition(P);
    return {{Box.Min.X,Box.Min.Y,Box.Min.Z},{Box.Max.X,Box.Max.Y,Box.Max.Z}};
}

int32 FTreeDataMapper::SourceIndex(const experiment::TreeMaterial& Source,const experiment::TreeCell& Target)
{
    // Subtraction and splitting only clip individual cells; a retained target
    // therefore has exactly one parent. Check the entire cell, not its centre.
    for (size_t I=0;I<Source.solid.size();++I)
    {
        bool bInside=true;
        const auto Planes=experiment::TreeCutGeometry::Planes(Source.solid[I]);
        for (const auto& Face:Target.faces)
            for (auto P:Face)
                for (const auto& Plane:Planes)
                    if (Vector(Plane.normal).Dot(Vector(P))>Plane.limit+1.e-8) bInside=false;
        if (bInside) return int32(I);
    }
    return INDEX_NONE;
}
