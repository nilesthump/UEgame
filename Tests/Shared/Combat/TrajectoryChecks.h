#pragma once
#include "experiment/Combat/AttackDirectionRules.h"
#include "experiment/Combat/LatitudeTrajectory.h"
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace experiment::checks {
namespace combat_fixture {
inline constexpr SphericalFrame Frame{{},100,{0,1,0},{0,0,1},{1,0,0},{0,0,1},{1,0,0}};
inline bool Near(double value,double expected,double tol=1e-9) {
    return std::abs(value-expected)<tol;
}
}

inline bool LatitudePath() {
    using namespace combat_fixture;
    constexpr double pi=std::numbers::pi;
    const double offset=110/std::sqrt(2.);
    for (double sign : {-1.,1.}) {
        const LatitudeLaunch east{Frame,{offset,0,offset},{0,sign,0},100};
        const auto p=LatitudeTrajectory::SampleAtDistance(east,100);
        const auto bound=LatitudeTrajectory::BoundCurvature(east,0,100);
        const double lambda=sign*100/offset;
        if (!p || !bound || !Near(p->latitudeRadians,pi/4) || !Near(p->longitudeRadians,lambda) ||
            !Near(p->positionMeters.z,offset) || !Near(p->positionMeters.x,offset*std::cos(lambda)) ||
            !Near(p->positionMeters.y,offset*std::sin(lambda)) || !Near(*bound,1/offset)) return false;
        const auto north=LatitudeTrajectory::SampleAtDistance({Frame,{110,0,0},{0,0,sign},100},100);
        if (!north || !Near(north->latitudeRadians,sign*100/110) || north->longitudeRadians!=0) return false;
        const LatitudeLaunch pitch{Frame,{110,0,0},{sign*std::sin(pi/9),std::cos(pi/9),0},100};
        const auto rise=LatitudeTrajectory::SampleAtDistance(pitch,100);
        if (!rise || !Near(rise->radiusMeters,110+sign*100*std::sin(pi/9)) ||
            !Near(rise->longitudeRadians,sign*std::log(rise->radiusMeters/110)/std::tan(pi/9))) return false;
    }
    for (const Vec3d heading : {Vec3d{1,5,-3},Vec3d{-1,5,3},Vec3d{1e-11,1,1e-11}}) {
        const LatitudeLaunch arc{Frame,{100,0,0},heading,80};
        const auto start=LatitudeTrajectory::SampleAtDistance(arc,0);
        const auto p=LatitudeTrajectory::SampleAtDistance(arc,50);
        const auto a=LatitudeTrajectory::SampleAtDistance(arc,49.999);
        const auto b=LatitudeTrajectory::SampleAtDistance(arc,50.001);
        const auto k=LatitudeTrajectory::BoundCurvature(arc,49.999,50.001);
        if (!start || start->positionMeters!=arc.muzzleMeters || !a || !b || !p || !k ||
            p->radiusMeters==100 || p->latitudeRadians==0 ||
            !Near(p->direction.x,(b->positionMeters.x-a->positionMeters.x)/.002) ||
            !Near(p->direction.y,(b->positionMeters.y-a->positionMeters.y)/.002) ||
            !Near(p->direction.z,(b->positionMeters.z-a->positionMeters.z)/.002) ||
            std::hypot(a->direction.x-b->direction.x,a->direction.y-b->direction.y,
                a->direction.z-b->direction.z)>.002*(*k)+1e-12) return false;
    }
    SphericalFrame rotated=Frame;
    rotated.centerMeters={9,8,7};
    rotated.northAxis={1,0,0};
    rotated.primeMeridian={0,1,0};
    const auto seam=LatitudeTrajectory::SampleAtDistance({rotated,{9,-92,7},{0,0,-1},100},50);
    return seam && Near(seam->positionMeters.x,9) && Near(seam->positionMeters.y,8-100*std::cos(.5))
        && Near(seam->positionMeters.z,7-100*std::sin(.5));
}

inline bool LaunchDomain() {
    using namespace combat_fixture;
    LaunchEnvelope volume{100,120,.7,60,.5,.01,30,1.5};
    if (!LatitudeTrajectory::ValidateLaunchDomain(Frame,volume)) return false;
    volume.maximumAbsLatitudeRadians=.851;
    if (LatitudeTrajectory::ValidateLaunchDomain(Frame,volume)) return false;
    volume.maximumAbsLatitudeRadians=.2;
    volume.minimumValidRadiusMeters=39.5;
    if (LatitudeTrajectory::ValidateLaunchDomain(Frame,volume)) return false;
    const LatitudeLaunch down{Frame,{0,0,100},{0,0,-1},110};
    const auto p=LatitudeTrajectory::SampleAtDistance(down,99);
    const auto k=LatitudeTrajectory::BoundCurvature(down,0,99);
    return p && p->positionMeters==Vec3d{0,0,1} && k && *k==0 &&
        !LatitudeTrajectory::SampleAtDistance(down,100) && !LatitudeTrajectory::SampleAtDistance(down,-1) &&
        !LatitudeTrajectory::SampleAtDistance(down,std::numeric_limits<double>::quiet_NaN()) &&
        !LatitudeTrajectory::SampleAtDistance({Frame,{0,0,100},{1,0,0},10},1) &&
        !LatitudeTrajectory::SampleAtDistance({Frame,{100,0,0},{0,0,1},160},160) &&
        !LatitudeTrajectory::SampleAtDistance({Frame,{100,0,0},{0,0,1},10},11) &&
        !LatitudeTrajectory::SampleAtDistance({Frame,{100,0,0},{},10},1) &&
        !LatitudeTrajectory::BoundCurvature(down,10,9);
}

inline bool AttackDirection() {
    using namespace combat_fixture;
    std::array<GoblinReference,2> targets{{{1,1,{-100,0,0},true},{2,1,{100,0,0},false}}};
    DirectionSnapshot s{Frame,{100,0,0},{0,1,0},AttackAxis::Projectile,1e-9,targets,2};
    auto toward=[&](){return AttackDirectionRules::EvaluateTowardGoblin(s);};
    if (toward()!=true) return false;
    s.aim={0,-1,0};
    if (toward()!=false) return false;
    s.aim={-1,0,0};
    s.axis=AttackAxis::Swing;
    if (toward()!=true) return false;
    s.axis=AttackAxis::Projectile;
    if (toward()!=false) return false;
    targets[0].positionMeters={120,0,0};
    s.aim={1,0,0};
    if (toward()!=true) return false;
    targets[0].positionMeters=s.sourceMeters;
    if (toward()!=true) return false;
    for (const Vec3d heading : {Vec3d{1,4,2},Vec3d{1,4,1e-10},Vec3d{-1,-4,2}}) {
        s.sourceMeters={-100,0,0};
        s.aim=heading;
        const auto endpoint=LatitudeTrajectory::SampleAtDistance({Frame,s.sourceMeters,heading,60},60);
        if (!endpoint) return false;
        targets[0].positionMeters=endpoint->positionMeters;
        if (toward()!=true || s.aim!=heading) return false;
    }
    targets[1].entity=1;
    if (toward().has_value()) return false;
    targets[1].entity=2;
    s.requiredCount=3;
    if (toward().has_value()) return false;
    s.requiredCount=2;
    targets[0].positionMeters={};
    return !toward().has_value();
}
}
