#pragma once
#include "World/Trees/TreeWorldTypes.h"

class UTreeGeometryConfig;
struct FCombatEnvironmentSpan;

struct FTreeDataMapper
{
    static std::optional<experiment::TreeMaterial> Initial(const UTreeGeometryConfig& Config,uint64 Lineage);
    static FVector Vector(experiment::Vec3d V) { return {V.x,V.y,V.z}; }
    static experiment::Vec3d Value(FVector V) { return {V.X,V.Y,V.Z}; }
    static TOptional<experiment::TreeStroke> Stroke(const FCombatEnvironmentSpan& Input,
        const FTreeMotionSample& Motion,const experiment::TreeMaterial& Wood);
    static experiment::material::BoundsCm Bounds(TConstArrayView<FTreeRegionSample> Regions,const FTransform& Pose);
    static int32 SourceIndex(const experiment::TreeMaterial& Source,const experiment::TreeCell& Target);
};
