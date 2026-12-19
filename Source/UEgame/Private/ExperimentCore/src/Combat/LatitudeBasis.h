#pragma once
#include "experiment/Spherical/SphericalMath.h"
#include <cmath>
#include <numbers>

namespace experiment::latitude {
inline constexpr double HalfPi = std::numbers::pi_v<double>/2.0;
inline Vec3d Add(Vec3d a, Vec3d b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Vec3d Sub(Vec3d a, Vec3d b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec3d Scale(Vec3d a, double k) { return {a.x*k,a.y*k,a.z*k}; }
inline double Dot(Vec3d a, Vec3d b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline Vec3d Cross(Vec3d a, Vec3d b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline double Length(Vec3d a) { return std::hypot(a.x,a.y,a.z); }
inline bool Finite(Vec3d a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
inline Vec3d Unit(Vec3d a, double size) { return {a.x/size,a.y/size,a.z/size}; }
inline Vec3d Unit(Vec3d a) { return Unit(a,Length(a)); }
struct Coordinates {
    Vec3d up, east, north;
    double radius{}, phi{}, lambda{};
};
inline std::optional<Coordinates> Locate(const SphericalFrame& f, Vec3d world) {
    const auto p=Sub(world,f.centerMeters);
    const auto radius=Length(p);
    if (!std::isfinite(radius) || radius<=0) return {};
    const auto up=Unit(p,radius);
    const auto k=Unit(f.northAxis);
    const auto h=Cross(k,up);
    const auto magnitude=Length(h);
    if (magnitude==0) return Coordinates{up,{},{},radius,std::copysign(HalfPi,Dot(k,up)),0};
    const auto east=Unit(h,magnitude);
    const auto e90=Unit(Cross(k,f.primeMeridian));
    return Coordinates{up,east,Cross(up,east),radius,std::atan2(Dot(up,k),magnitude),
        std::atan2(Dot(up,e90),Dot(up,Cross(e90,k)))};
}

// q = delta(phi) / delta(asinh(tan(phi))). The half-angle form avoids
// subtracting nearly equal Mercator coordinates for almost eastward flights.
inline double LatitudeScale(double a, double b, double delta) {
    if (delta==0) return std::cos(a);
    const double t=std::sin(delta*.5)/std::cos((a+b)*.5);
    if (std::abs(t)>.5)
        return delta/(std::asinh(std::tan(b))-std::asinh(std::tan(a)));
    return t==0 ? std::cos(a) : delta/(2*std::atanh(t));
}
}
