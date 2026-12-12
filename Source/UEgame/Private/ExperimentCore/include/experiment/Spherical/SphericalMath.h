#pragma once
#include <optional>

namespace experiment {

struct Vec3d {
    double x{}, y{}, z{};
    bool operator==(const Vec3d&) const = default;
};

struct SphericalFrame {
    Vec3d centerMeters;
    double radiusMeters{};
    Vec3d east, north, up;
    Vec3d northAxis, primeMeridian;
    bool operator==(const SphericalFrame&) const = default;
};

struct SurfaceProjection {
    Vec3d unitNormal;
    double heightMeters{};
    std::optional<Vec3d> tangentHeading;
};

class SphericalMath {
public:
    [[nodiscard]] static bool IsValid(const SphericalFrame&) noexcept;
    [[nodiscard]] static std::optional<SurfaceProjection> TryProject(
        const SphericalFrame&, Vec3d positionMeters, Vec3d forward) noexcept;
};

}
