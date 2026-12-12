#pragma once
#include "Math/Vector.h"
#include "experiment/Spherical/SphericalMath.h"

struct FSphericalDataMapper
{
    static experiment::Vec3d Direction(const FVector& V) { return {V.X, V.Y, V.Z}; }
    static experiment::Vec3d Meters(const FVector& Centimeters) { return Direction(Centimeters / 100.0); }
    static FVector ToVector(experiment::Vec3d V) { return FVector(V.x, V.y, V.z); }
    static FVector Centimeters(experiment::Vec3d Meters) { return ToVector(Meters) * 100.0; }
};
