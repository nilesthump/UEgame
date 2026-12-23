#include "World/Trees/TreeMeshBuilder.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "PhysicsEngine/AggregateGeom.h"

bool FTreeMeshBuilder::BuildCandidate(const FTreeMaterialState& State,UE::Geometry::FDynamicMesh3& Mesh,
    FKAggregateGeom& Collision,TArray<FTreeRegionSample>& Regions)
{
    const auto& Wood=State.Wood;
    if (Wood.solid.empty() || Wood.solid.size()!=static_cast<size_t>(State.RegionIds.Num())) return false;
    Mesh.EnableAttributes();
    Mesh.Attributes()->EnableMaterialID();
    // Independent closed pieces preserve the actual cut walls and cap faces.
    // No collision hull ever spans two pieces, even where they share a seam.
    for (const auto& Cell:Wood.solid)
    {
        if (!experiment::TreeCutGeometry::Valid(Cell)) return false;
        const int32 Index=Regions.Num();
        auto& Region=Regions.AddDefaulted_GetRef();
        Region.Region=State.RegionIds[Index];
        Region.VolumeCm3=experiment::TreeCutGeometry::Volume(Cell)*1.e6;
        const int32 Base=Mesh.VertexCount();
        for (const auto& Face:Cell.faces)
        {
            TArray<int32> Ring;
            for (const auto& P:Face)
            {
                const FVector Point(P.x*100,P.y*100,P.z*100);
                int32 Id=Region.LocalCm.IndexOfByPredicate([&](FVector V){return Point.Equals(V,1.e-6);});
                if (Id==INDEX_NONE)
                {
                    Id=Region.LocalCm.Add(Point);
                    if (Mesh.AppendVertex(Point)!=Base+Id) return false;
                }
                Ring.Add(Id);
            }
            const auto Normal=FVector::CrossProduct(Region.LocalCm[Ring[1]]-Region.LocalCm[Ring[0]],
                Region.LocalCm[Ring[2]]-Region.LocalCm[Ring[0]]).GetSafeNormal();
            bool bBark=false;
            for (size_t Side=0;Side<Wood.outline.size();++Side)
            {
                const auto P=Wood.outline[Side],Q=Wood.outline[(Side+1)%Wood.outline.size()];
                const auto N=FVector(Q.y-P.y,P.x-Q.x,0).GetSafeNormal();
                if (N.Equals(Normal,1.e-6) && FMath::Abs(N.Dot(Region.LocalCm[Ring[0]]-FVector(P.x,P.y,0)*100))<1.e-5)
                    bBark=true;
            }
            for (int32 I=2;I<Ring.Num();++I)
            {
                Region.Indices.Append({Ring[0],Ring[I-1],Ring[I]});
                const int32 Triangle=Mesh.AppendTriangle(Base+Ring[0],Base+Ring[I],Base+Ring[I-1]);
                if (Triangle<0) return false;
                Mesh.Attributes()->GetMaterialID()->SetValue(Triangle,bBark ? 0 : 1);
            }
        }
        auto& Convex=Collision.ConvexElems.AddDefaulted_GetRef();
        Convex.VertexData=Region.LocalCm;
        Convex.UpdateElemBox();
    }
    return Mesh.IsClosed() && Mesh.CheckValidity({},UE::Geometry::EValidityCheckFailMode::ReturnOnly);
}
