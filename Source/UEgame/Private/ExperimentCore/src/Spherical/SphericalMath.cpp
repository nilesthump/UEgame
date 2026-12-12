#include "experiment/Spherical/SphericalMath.h"
#include <cmath>

namespace experiment {
namespace {
constexpr double BasisTolerance = 1e-8;

bool Finite(Vec3d v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
double Length(Vec3d v) { return std::hypot(v.x, v.y, v.z); }
double Dot(Vec3d a, Vec3d b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
Vec3d Cross(Vec3d a, Vec3d b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
Vec3d Divide(Vec3d v, double n) { return {v.x/n, v.y/n, v.z/n}; }
bool IsUnit(Vec3d v) { return std::abs(Length(v) - 1.0) <= BasisTolerance; }
bool Perpendicular(Vec3d a, Vec3d b) { return std::abs(Dot(a,b)) <= BasisTolerance; }
}

bool SphericalMath::IsValid(const SphericalFrame& f) noexcept {
    return Finite(f.centerMeters) && std::isfinite(f.radiusMeters) && f.radiusMeters > 0.0 &&
        IsUnit(f.east) && IsUnit(f.north) && IsUnit(f.up) &&
        Perpendicular(f.east, f.north) && Perpendicular(f.east, f.up) && Perpendicular(f.north, f.up) &&
        Dot(Cross(f.east, f.north), f.up) > 1.0 - 4.0*BasisTolerance &&
        IsUnit(f.northAxis) && IsUnit(f.primeMeridian) && Perpendicular(f.northAxis, f.primeMeridian);
}

std::optional<SurfaceProjection> SphericalMath::TryProject(
    const SphericalFrame& f, Vec3d positionMeters, Vec3d forward) noexcept {
    if (!IsValid(f) || !Finite(positionMeters) || !Finite(forward)) return std::nullopt;
    const Vec3d radial{positionMeters.x-f.centerMeters.x, positionMeters.y-f.centerMeters.y,
                       positionMeters.z-f.centerMeters.z};
    const double distance = Length(radial);
    if (!std::isfinite(distance) || distance == 0.0) return std::nullopt;
    const Vec3d n = Divide(radial, distance);
    SurfaceProjection result{n, distance-f.radiusMeters, std::nullopt};
    const double magnitude = Length(forward);
    if (!std::isfinite(magnitude)) return std::nullopt;
    if (magnitude > 0.0) {
        const Vec3d unit = Divide(forward, magnitude);
        const double radialPart = Dot(unit,n);
        const Vec3d tangent{unit.x-radialPart*n.x, unit.y-radialPart*n.y, unit.z-radialPart*n.z};
        const double strength = Length(tangent);
        if (strength > 1e-10) result.tangentHeading = Divide(tangent, strength);
    }
    return result;
}
}
