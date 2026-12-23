#pragma once
#include "Environment/EnvironmentTypes.h"

struct FEnvironmentDataMapper
{
    static experiment::Vec3d Meters(FVector Cm) { return {Cm.X*.01,Cm.Y*.01,Cm.Z*.01}; }
    static FVector Cm(experiment::Vec3d Value) { return FVector(Value.x,Value.y,Value.z)*100.; }
    static bool Capture(const FTreeMotionSample& Body,const FTreeRegionSample& Region,FEnvironmentPath& Out);
    static bool Intersect(const FEnvironmentPath& Old,const experiment::material::RetainedRegion& Part,
                          FEnvironmentPath& Out);
    static experiment::Vec3d Centroid(const FEnvironmentPath& Path,double Alpha);
};
