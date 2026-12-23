#pragma once
#include "World/Trees/TreeWorldTypes.h"

struct FKAggregateGeom;
namespace UE::Geometry { class FDynamicMesh3; }

struct FTreeMeshBuilder
{
    static bool BuildCandidate(const FTreeMaterialState& State,UE::Geometry::FDynamicMesh3& Mesh,
        FKAggregateGeom& Collision,TArray<FTreeRegionSample>& Regions);
};
