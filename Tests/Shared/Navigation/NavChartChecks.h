#pragma once
#include "experiment/Navigation/NavChartMath.h"
#include <cmath>
#include <limits>

namespace experiment::checks {

inline bool NavChartRoundTrip() {
    const NavChartDomain d{{{11,20,30},100,{0,1,0},{0,0,1},{1,0,0},{0,0,1},{0,1,0}},0.8,-12,35};
    for (const double height : {-11.0,0.0,24.0})
        for (const double x : {-45.0,0.0,45.0})
            for (const double y : {-30.0,0.0,30.0}) {
                const auto world = NavChartMath::NavToWorld(d,{x,y,height});
                if (!world) return false;
                const auto nav = NavChartMath::WorldToNav(d,*world);
                if (!nav || std::hypot(nav->x-x,nav->y-y,nav->z-height) > 1e-9) return false;
            }
    const auto apex = NavChartMath::NavToWorld(d,{0,0,10});
    const auto edge = NavChartMath::WorldToNav(d,{91,80,30});
    const auto edgeWorld = NavChartMath::NavToWorld(d,{75,0,0});
    const double e = 1/std::sqrt(2.0), n = 1/std::sqrt(6.0), u = 1/std::sqrt(3.0);
    const NavChartDomain tilted{{{12345.6789,-23456.789,9876.543},100,
                                 {e,-e,0},{n,n,-2*n},{u,u,u},{0,0,1},{0,1,0}},0.8,-12,35};
    // The outer disk and both radial faces meet here. Translating the centre
    // and rotating the frame exercises cancellation that an axis-aligned chart hides.
    for (double height : {-12.0,35.0}) {
        const Vec3d original{45,60,height};
        const auto atEdge = NavChartMath::NavToWorld(tilted,original);
        if (!atEdge) return false;
        const auto returned = NavChartMath::WorldToNav(tilted,*atEdge);
        if (!returned || std::hypot(returned->x-45,returned->y-60,returned->z-height)>1e-9 ||
            !NavChartMath::NavToWorld(tilted,*returned)) return false;
    }
    auto generous = tilted;
    generous.minimumUpCosine = 0.79;
    generous.maximumHeightMeters = 36;
    const auto outsideAngle = NavChartMath::NavToWorld(generous,{45.001,60,35});
    const auto outsideHeight = NavChartMath::NavToWorld(generous,{45,60,35.001});
    if (!outsideAngle || !outsideHeight || NavChartMath::WorldToNav(tilted,*outsideAngle) ||
        NavChartMath::WorldToNav(tilted,*outsideHeight)) return false;
    const double inf = std::numeric_limits<double>::infinity();
    return apex && *apex == Vec3d{121,20,30} && edge && std::abs(edge->x-75) < 1e-12 &&
        edgeWorld && std::abs(edgeWorld->y-80)<1e-12 &&
        !NavChartMath::WorldToNav(d,d.frame.centerMeters) && !NavChartMath::WorldToNav(d,{-89,20,30}) &&
        !NavChartMath::WorldToNav(d,{121,inf,0}) && !NavChartMath::NavToWorld(d,{75.1,0,0}) &&
        !NavChartMath::NavToWorld(d,{0,0,36}) && !NavChartMath::NavToWorld(d,{0,inf,0});
}

inline bool NavChartScaleBounds() {
    NavChartDomain d{{{},100,{1,0,0},{0,1,0},{0,0,1},{0,1,0},{1,0,0}},0.8,-10,25};
    const auto bounds = NavChartMath::ScaleBounds(d);
    if (!bounds || std::abs(bounds->minimumHorizontalScale - 0.8) > 1e-12 ||
        std::abs(bounds->maximumHorizontalScale - 100.0 / (90*0.64)) > 1e-12) return false;
    const double angle = 0.6, delta = 1e-5, r = 90.01;
    auto map = [&](double theta) { return NavChartMath::WorldToNav(d,{r*std::sin(theta),0,r*std::cos(theta)}); };
    const auto a = map(angle), b = map(angle+delta);
    if (!a || !b) return false;
    const double sampledScale = (b->x-a->x)/(r*delta);
    if (sampledScale <= 1.0 || sampledScale > bounds->maximumHorizontalScale) return false;
    d.minimumHeightMeters = -100;
    if (NavChartMath::ValidateDomain(d)) return false;
    d.minimumHeightMeters = 0;
    d.minimumUpCosine = 1e-14;
    if (NavChartMath::ValidateDomain(d)) return false;
    d.minimumUpCosine = 0.8;
    d.frame.centerMeters = {1e25,0,0};
    if (NavChartMath::ValidateDomain(d) || NavChartMath::NavToWorld(d,{})) return false;
    d.frame.centerMeters = {};
    d.frame.up = {0,0,1.000000001};
    if (!SphericalMath::IsValid(d.frame) || NavChartMath::ValidateDomain(d) ||
        NavChartMath::NavToWorld(d,{0,0,d.maximumHeightMeters})) return false;
    d.frame.up = {0,0,1};
    d.minimumUpCosine = std::numeric_limits<double>::quiet_NaN();
    return !NavChartMath::ScaleBounds(d) && !NavChartMath::NavToWorld(d,{});
}
}
