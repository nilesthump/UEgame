#include "experiment/Combat/LatitudeTrajectory.h"
#include "LatitudeBasis.h"
#include <algorithm>

namespace experiment {
namespace {
using namespace latitude;
struct Course {
    Coordinates origin;
    double radial{}, north{}, east{};
};

std::optional<Course> MakeCourse(const LatitudeLaunch& launch) {
    const double speed=Length(launch.direction);
    if (!SphericalMath::IsValid(launch.frame) || !std::isfinite(speed) || speed<=0 ||
        !std::isfinite(launch.rangeMeters) || launch.rangeMeters<=0) return {};
    const auto origin=Locate(launch.frame,launch.muzzleMeters);
    if (!origin) return {};
    const auto d=Unit(launch.direction,speed);
    const double radial=std::clamp(Dot(d,origin->up),-1.,1.);
    if (Length(Cross(d,origin->up))==0)
        return Course{*origin,std::copysign(1.,radial),0,0};
    if (std::abs(origin->phi)>=HalfPi) return {};
    return Course{*origin,radial,Dot(d,origin->north),Dot(d,origin->east)};
}

std::optional<LatitudeSample> At(const LatitudeLaunch& launch,const Course& c,double s) {
    if (!std::isfinite(s) || s<0 || s>launch.rangeMeters) return {};
    const auto& o=c.origin;
    const double r=o.radius+c.radial*s;
    if (!std::isfinite(r) || r<=0) return {};
    if (s==0) return LatitudeSample{launch.muzzleMeters,Unit(launch.direction),o.radius,o.phi,o.lambda};
    if (c.north==0 && c.east==0) {
        const auto pos=Add(launch.frame.centerMeters,Scale(o.up,r));
        if (!Finite(pos)) return {};
        return LatitudeSample{pos,Scale(o.up,c.radial),r,o.phi,o.lambda};
    }
    const double x=c.radial*s/o.radius;
    const double integral=(s/o.radius)*(x==0 ? 1. : std::log1p(x)/x);
    const double deltaPhi=c.north*integral;
    const double phi=o.phi+deltaPhi;
    if (!std::isfinite(phi) || std::abs(phi)>=HalfPi) return {};
    const double q=LatitudeScale(o.phi,phi,deltaPhi);
    const double longitude=o.lambda+c.east*integral/q;
    if (!std::isfinite(longitude) || !(q>0)) return {};
    const auto k=Unit(launch.frame.northAxis);
    const auto e90=Unit(Cross(k,launch.frame.primeMeridian));
    const auto horizontal=Add(Scale(Cross(e90,k),std::cos(longitude)),Scale(e90,std::sin(longitude)));
    const auto up=Add(Scale(horizontal,std::cos(phi)),Scale(k,std::sin(phi)));
    const auto east=Cross(k,horizontal);
    const auto pos=Add(launch.frame.centerMeters,Scale(up,r));
    const auto dir=Add(Scale(up,c.radial),Add(Scale(Cross(up,east),c.north),Scale(east,c.east)));
    if (!Finite(pos) || !Finite(dir)) return {};
    return LatitudeSample{pos,dir,r,phi,longitude};
}
}

bool LatitudeTrajectory::ValidateLaunchDomain(const SphericalFrame& frame,const LaunchEnvelope& e) noexcept {
    for (const auto v : {e.minimumMuzzleRadiusMeters,e.maximumMuzzleRadiusMeters,e.maximumAbsLatitudeRadians,
         e.maximumRangeMeters,e.projectileRadiusMeters,e.spatialErrorMeters,e.minimumValidRadiusMeters,e.latitudeLimitRadians})
        if (!std::isfinite(v)) return false;
    const double margin=e.projectileRadiusMeters+e.spatialErrorMeters;
    const double lower=e.minimumMuzzleRadiusMeters-e.maximumRangeMeters;
    if (!SphericalMath::IsValid(frame) || e.minimumMuzzleRadiusMeters>e.maximumMuzzleRadiusMeters ||
        e.maximumRangeMeters<=0 || e.projectileRadiusMeters<=0 || e.spatialErrorMeters<0 ||
        e.minimumValidRadiusMeters<=0 || lower-margin<=e.minimumValidRadiusMeters ||
        !std::isfinite(e.maximumMuzzleRadiusMeters+e.maximumRangeMeters+margin) ||
        e.maximumAbsLatitudeRadians<0 || e.latitudeLimitRadians>=latitude::HalfPi) return false;
    // Every centre on an arc of length s lies in the Euclidean ball of
    // radius s about the muzzle. Include its collision volume and curve error.
    return e.maximumAbsLatitudeRadians+
        std::asin((e.maximumRangeMeters+margin)/e.minimumMuzzleRadiusMeters)<e.latitudeLimitRadians;
}

std::optional<LatitudeSample> LatitudeTrajectory::SampleAtDistance(const LatitudeLaunch& launch,double s) noexcept {
    const auto course=MakeCourse(launch);
    return course ? At(launch,*course,s) : std::nullopt;
}

std::optional<double> LatitudeTrajectory::BoundCurvature(const LatitudeLaunch& launch,double start,double end) noexcept {
    const auto course=MakeCourse(launch);
    if (!course || end<start) return {};
    const auto a=At(launch,*course,start);
    const auto b=At(launch,*course,end);
    if (!a || !b) return {};
    const double tangent=std::hypot(course->north,course->east);
    if (!tangent) return 0.;
    // Both radius and latitude are monotone on a valid constant-course arc.
    const double phi=std::max(std::abs(a->latitudeRadians),std::abs(b->latitudeRadians));
    const double bound=tangent*std::hypot(1.,course->east*std::tan(phi))/std::min(a->radiusMeters,b->radiusMeters);
    if (!std::isfinite(bound)) return {};
    return bound;
}
}
