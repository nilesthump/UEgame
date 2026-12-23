#include "Environment/EnvironmentDataMapper.h"

FTransform FEnvironmentPath::Pose(double Alpha) const
{
    if (Alpha<=0 || !Body->TravelCm) return Body->Begin;
    return Alpha>=1 ? Body->End : Body->Sample(Alpha);
}

bool FEnvironmentDataMapper::Capture(const FTreeMotionSample& Body,const FTreeRegionSample& Region,
                                     FEnvironmentPath& Out)
{
    if (!Body.Key.entity || !Body.Key.generation || !Body.Key.geometryRevision || !Body.Key.poseRevision ||
        !Body.Lineage || !Region.Region || Region.Indices.Num()%3 || !Body.Begin.IsValid() ||
        !Body.End.IsValid() || !FMath::IsFinite(Body.TravelCm) || Body.TravelCm<0) return false;
    Out.Body=&Body;
    for (const auto& P:Region.LocalCm) Out.Hull.points.push_back(Meters(P));
    for (int32 I=0;I<Region.Indices.Num();I+=3)
        Out.Hull.faces.push_back({uint32(Region.Indices[I]),uint32(Region.Indices[I+1]),uint32(Region.Indices[I+2])});
    const auto Volume=experiment::EnvironmentGeometry::Volume(Out.Hull);
    if (!Volume || !FMath::IsNearlyEqual(*Volume,Region.VolumeCm3*1.e-6,*Volume*1.e-6)) return false;
    Out.Volume=*Volume;
    return true;
}

bool FEnvironmentDataMapper::Intersect(const FEnvironmentPath& Old,const experiment::material::RetainedRegion& Part,
                                        FEnvironmentPath& Out)
{
    using namespace experiment;
    if (Part.source!=Old.Body->Key || !Part.target.entity || !Part.target.generation ||
        !Part.target.geometryRevision || !Part.target.poseRevision || !Part.targetRegion ||
        Part.materialLineage!=Old.Body->Lineage) return false;
    Out.Body=Old.Body;
    EnvironmentCoverage Target;
    for (const auto& Vertex:Part.vertices)
    {
        const auto A=Vertex.sourceLocal,B=Vertex.targetLocal;
        const auto P=Meters(FVector(A[0],A[1],A[2]));
        const auto Offset=EnvironmentGeometry::GapOnFrozenHull({P,0},Old.Hull);
        if (!Offset || *Offset>1.e-6) return false;
        Out.Hull.points.push_back(P);
        Target.points.push_back(Meters(FVector(B[0],B[1],B[2])));
    }
    Out.Hull.faces.assign(Part.triangles.begin(),Part.triangles.end());
    Target.faces=Out.Hull.faces;
    const auto Volume=EnvironmentGeometry::Volume(Out.Hull);
    const auto Mapped=EnvironmentGeometry::Volume(Target);
    if (!Volume || !Mapped || !FMath::IsNearlyEqual(*Volume,*Mapped,*Volume*1.e-6)) return false;
    Out.Volume=*Volume;
    return true;
}

experiment::Vec3d FEnvironmentDataMapper::Centroid(const FEnvironmentPath& Path,double Alpha)
{
    FVector Sum=FVector::ZeroVector;
    for (const auto& P:Path.Hull.points) Sum+=Cm(P);
    return Meters(Path.Pose(Alpha).TransformPosition(Sum/double(Path.Hull.points.size())));
}
