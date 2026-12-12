#include "experiment/Navigation/NavChartMath.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace experiment {
namespace {
double Dot(Vec3d a, Vec3d b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
bool Finite(Vec3d v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
// Subtracting the translated centre loses a few ulps of the world coordinates.
double HeightRoundoff(const NavChartDomain& d) {
    const auto& c = d.frame.centerMeters;
    const double magnitude = std::max({std::abs(c.x), std::abs(c.y), std::abs(c.z),
                                       d.frame.radiusMeters + d.maximumHeightMeters});
    return 32 * std::numeric_limits<double>::epsilon() * magnitude;
}
double MinimumAcceptedCosine(const NavChartDomain& d) {
    const double slack = 32 * std::numeric_limits<double>::epsilon() +
                         HeightRoundoff(d) / (d.frame.radiusMeters + d.minimumHeightMeters);
    return d.minimumUpCosine - slack;
}
}

bool NavChartMath::ValidateDomain(const NavChartDomain& d) noexcept {
    const double radius = d.frame.radiusMeters;
    const double minRadius = radius + d.minimumHeightMeters;
    const double maxRadius = radius + d.maximumHeightMeters;
    if (!SphericalMath::IsValid(d.frame) || !(d.minimumUpCosine > 0 && d.minimumUpCosine <= 1) ||
        !(minRadius > 0 && std::isfinite(maxRadius)) || !(d.minimumHeightMeters <= d.maximumHeightMeters)) return false;
    // The inverse uses the transpose as the inverse basis. A frame accepted
    // for approximate spatial projection can still be too skewed for this.
    constexpr double BasisRoundoff=8*std::numeric_limits<double>::epsilon();
    const auto& f=d.frame;
    if (std::abs(Dot(f.east,f.east)-1)>BasisRoundoff || std::abs(Dot(f.north,f.north)-1)>BasisRoundoff ||
        std::abs(Dot(f.up,f.up)-1)>BasisRoundoff || std::abs(Dot(f.east,f.north))>BasisRoundoff ||
        std::abs(Dot(f.east,f.up))>BasisRoundoff || std::abs(Dot(f.north,f.up))>BasisRoundoff) return false;
    const double heightSlack = HeightRoundoff(d);
    const double minCosine = MinimumAcceptedCosine(d);
    // A chart whose world origin swallows the cap, or whose horizon cannot
    // be resolved in this frame, cannot promise finite round trips or clearance.
    if (heightSlack > 1e-9*minRadius || minCosine < 0.999*d.minimumUpCosine) return false;
    const double largestScale = radius / (minRadius-heightSlack) / minCosine / minCosine;
    return std::isfinite(largestScale) && radius / (maxRadius+heightSlack) > 0;
}

std::optional<Vec3d> NavChartMath::WorldToNav(const NavChartDomain& d, Vec3d world) noexcept {
    if (!ValidateDomain(d)) return std::nullopt;
    const auto p = SphericalMath::TryProject(d.frame, world, {});
    if (!p) return std::nullopt;
    const double slack = HeightRoundoff(d);
    if (p->heightMeters < d.minimumHeightMeters - slack || p->heightMeters > d.maximumHeightMeters + slack)
        return std::nullopt;
    const double cosine = Dot(p->unitNormal, d.frame.up);
    if (cosine < MinimumAcceptedCosine(d)) return std::nullopt;
    const Vec3d nav{d.frame.radiusMeters * Dot(p->unitNormal,d.frame.east) / cosine,
                    d.frame.radiusMeters * Dot(p->unitNormal,d.frame.north) / cosine,
                    std::clamp(p->heightMeters,d.minimumHeightMeters,d.maximumHeightMeters)};
    return Finite(nav) ? std::optional<Vec3d>{nav} : std::nullopt;
}

std::optional<Vec3d> NavChartMath::NavToWorld(const NavChartDomain& d, Vec3d nav) noexcept {
    if (!ValidateDomain(d) || !Finite(nav) || nav.z < d.minimumHeightMeters || nav.z > d.maximumHeightMeters)
        return std::nullopt;
    const auto& f = d.frame;
    const double x = nav.x / f.radiusMeters, y = nav.y / f.radiusMeters;
    const double cosine = 1.0 / std::hypot(x, y, 1.0);
    if (cosine < MinimumAcceptedCosine(d)) return std::nullopt;
    const double east = x*cosine, north = y*cosine, radius = f.radiusMeters + nav.z;
    const Vec3d world{
        f.centerMeters.x + radius * (east*f.east.x + north*f.north.x + cosine*f.up.x),
        f.centerMeters.y + radius * (east*f.east.y + north*f.north.y + cosine*f.up.y),
        f.centerMeters.z + radius * (east*f.east.z + north*f.north.z + cosine*f.up.z)};
    return Finite(world) ? std::optional<Vec3d>{world} : std::nullopt;
}

std::optional<NavChartScaleBounds> NavChartMath::ScaleBounds(const NavChartDomain& d) noexcept {
    if (!ValidateDomain(d)) return std::nullopt;
    // At polar angle t the gnomonic radial and azimuthal scales are R/(r cos²t)
    // and R/(r cos t). The height coordinate is the physical radial displacement.
    const double r = d.frame.radiusMeters;
    const double slack = HeightRoundoff(d), cosine = MinimumAcceptedCosine(d);
    return NavChartScaleBounds{r / (r+d.maximumHeightMeters+slack),
                               r / (r+d.minimumHeightMeters-slack) / cosine / cosine};
}
}
