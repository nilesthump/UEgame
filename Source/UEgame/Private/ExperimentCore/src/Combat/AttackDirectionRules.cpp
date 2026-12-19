#include "experiment/Combat/AttackDirectionRules.h"
#include "LatitudeBasis.h"
#include <algorithm>

namespace experiment {
namespace {
using namespace latitude;
std::optional<Vec3d> DirectionTo(const DirectionSnapshot& s,const Coordinates& from,Vec3d target) {
    if (s.axis==AttackAxis::Swing) {
        const auto delta=Sub(target,s.sourceMeters);
        if (!std::isfinite(Length(delta))) return {};
        return Unit(delta);
    }
    const auto to=Locate(s.frame,target);
    if (!to) return {};
    if (Length(Cross(from.up,to->up))==0 && Dot(from.up,to->up)>0)
        return Scale(from.up,to->radius>from.radius ? 1. : -1.);
    if (std::abs(from.phi)>=HalfPi || std::abs(to->phi)>=HalfPi) return {};
    const auto north=to->phi-from.phi;
    const auto q=LatitudeScale(from.phi,to->phi,north);
    double delta=to->lambda-from.lambda;
    if (delta<=-std::numbers::pi) delta+=2*std::numbers::pi;
    if (delta>std::numbers::pi) delta-=2*std::numbers::pi;
    const auto east=q*delta;
    const auto dr=to->radius-from.radius;
    const auto up=std::abs(dr)<.5*from.radius ? std::log1p(dr/from.radius) :
        std::log(to->radius)-std::log(from.radius);
    const auto axis=Add(Scale(from.north,north),Add(Scale(from.east,east),Scale(from.up,up)));
    if (!Finite(axis) || !Length(axis)) return {};
    return Unit(axis);
}
}

std::optional<bool> AttackDirectionRules::EvaluateTowardGoblin(const DirectionSnapshot& s) noexcept {
    using namespace latitude;
    const auto speed=Length(s.aim);
    if (!SphericalMath::IsValid(s.frame) || !std::isfinite(speed) || speed<=0 ||
        !std::isfinite(s.thresholdRadians) || s.thresholdRadians<0 || s.thresholdRadians>std::numbers::pi ||
        (s.axis!=AttackAxis::Swing && s.axis!=AttackAxis::Projectile) || s.requiredCount!=s.roster.size()) return {};
    const auto from=Locate(s.frame,s.sourceMeters);
    if (!from) return {};
    const auto aim=Unit(s.aim,speed);
    bool toward=false;
    for (auto it=s.roster.begin(); it!=s.roster.end(); ++it) {
        if (!it->entity || !it->generation || !Finite(it->positionMeters) ||
            std::any_of(s.roster.begin(),it,[&](const auto& other){return other.entity==it->entity;})) return {};
        if (!it->alive) continue;
        if (it->positionMeters==s.sourceMeters) { toward=true; continue; }
        const auto direction=DirectionTo(s,*from,it->positionMeters);
        if (!direction) return {};
        toward |= std::atan2(Length(Cross(aim,*direction)),Dot(aim,*direction))<=s.thresholdRadians;
    }
    return toward;
}
}
