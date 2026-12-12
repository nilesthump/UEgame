#pragma once
#include "experiment/Spherical/SphericalMath.h"
#include <cmath>
#include <limits>

namespace experiment::checks {
inline bool SpatialProjection() {
    // At the center of the local cap, global north has a radial component.
    const SphericalFrame f{{11,20,30}, 100, {0,1,0}, {0,0,1}, {1,0,0},
                           {0.6,0,0.8}, {0.8,0,-0.6}};
    const auto subSurface = SphericalMath::TryProject(f, {11,116,30}, {3,8,4});
    if (!subSurface || !subSurface->tangentHeading || subSurface->unitNormal != Vec3d{0,1,0} ||
        subSurface->heightMeters != -4 || std::abs(subSurface->tangentHeading->x - 0.6) > 1e-10 ||
        std::abs(subSurface->tangentHeading->z - 0.8) > 1e-10) return false;
    const auto above = SphericalMath::TryProject(f, {121,20,30}, {1,0,0});
    if (!above || above->heightMeters != 10 || above->tangentHeading ||
        !SphericalMath::TryProject(f, {11,20,-70}, {}) || SphericalMath::TryProject(f, f.centerMeters, {})) return false;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    if (SphericalMath::TryProject(f, {nan,0,0}, {}) || SphericalMath::TryProject(f, {121,20,30}, {0,nan,0})) return false;
    auto invalid = f;
    invalid.radiusMeters = 0;
    if (SphericalMath::IsValid(invalid) || SphericalMath::TryProject(invalid,{1,2,3},{})) return false;
    invalid = f; invalid.primeMeridian = f.northAxis;
    if (SphericalMath::IsValid(invalid)) return false;
    invalid = f; invalid.up = {-1,0,0};
    if (SphericalMath::IsValid(invalid)) return false;
    invalid = f; invalid.north = f.east;
    return !SphericalMath::IsValid(invalid);
}
}
