#pragma once
#include "experiment/Spherical/SphericalMath.h"

namespace experiment {

// Frozen at the physical muzzle. Arc length is measured in the moving local
// north/east/up basis, independently of the rendering or collision step size.
struct LatitudeLaunch {
    SphericalFrame frame;
    Vec3d muzzleMeters, direction;
    double rangeMeters{};
};
struct LatitudeSample {
    Vec3d positionMeters, direction;
    double radiusMeters{}, latitudeRadians{}, longitudeRadians{};
};
struct LaunchEnvelope {
    double minimumMuzzleRadiusMeters{}, maximumMuzzleRadiusMeters{};
    double maximumAbsLatitudeRadians{}, maximumRangeMeters{};
    double projectileRadiusMeters{}, spatialErrorMeters{}, minimumValidRadiusMeters{};
    double latitudeLimitRadians{};
};
class LatitudeTrajectory {
public:
    // Conservative preparation check for every heading and pitch, including
    // airborne launches. Failure must keep this configuration out of play.
    [[nodiscard]] static bool ValidateLaunchDomain(const SphericalFrame&,const LaunchEnvelope&) noexcept;
    [[nodiscard]] static std::optional<LatitudeSample> SampleAtDistance(
        const LatitudeLaunch&,double distanceMeters) noexcept;
    [[nodiscard]] static std::optional<double> BoundCurvature(
        const LatitudeLaunch&,double startMeters,double endMeters) noexcept;
};

}
