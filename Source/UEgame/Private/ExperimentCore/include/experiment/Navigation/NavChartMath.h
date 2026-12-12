#pragma once
#include "experiment/Spherical/SphericalMath.h"

namespace experiment {

// Coordinates and heights are metres. The chart is fixed for one spatial binding.
struct NavChartDomain {
    SphericalFrame frame;
    double minimumUpCosine{};
    double minimumHeightMeters{}, maximumHeightMeters{};
};

struct NavChartScaleBounds {
    double minimumHorizontalScale{}, maximumHorizontalScale{};
};

class NavChartMath {
public:
    [[nodiscard]] static bool ValidateDomain(const NavChartDomain&) noexcept;
    [[nodiscard]] static std::optional<Vec3d> WorldToNav(const NavChartDomain&, Vec3d worldMeters) noexcept;
    [[nodiscard]] static std::optional<Vec3d> NavToWorld(const NavChartDomain&, Vec3d navMeters) noexcept;
    [[nodiscard]] static std::optional<NavChartScaleBounds> ScaleBounds(const NavChartDomain&) noexcept;
};

}
