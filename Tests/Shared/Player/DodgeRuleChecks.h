#pragma once
#include "experiment/Player/DodgeRules.h"
#include <array>
#include <limits>

namespace experiment::checks {
inline bool DodgeThreatSelection() {
    const Vec3d front{1,0,0}, left{0,-1,0}, right{0,1,0};
    std::array choices{DodgeCandidate{right,true,false,3,2}, DodgeCandidate{front,true,true,9,0},
        DodgeCandidate{left,true,false,3.0005,1}};
    std::array incoming{DodgeThreat{1,2,0,1,DodgeThreatKind::Horizontal},
        DodgeThreat{1,3,0,3,DodgeThreatKind::Horizontal}};
    DodgeSnapshot s{true,false,true,incoming,choices};
    auto result = DodgeRules::Evaluate(s);
    if (result.outcome != DodgeOutcome::Roll || result.direction != left) return false;
    incoming[1].kind = DodgeThreatKind::Vertical;
    if (DodgeRules::Evaluate(s).outcome != DodgeOutcome::Quickstep) return false;
    incoming[0].kind = DodgeThreatKind::Unarmed;
    s.threats = s.threats.first(1);
    if (DodgeRules::Evaluate(s).outcome != DodgeOutcome::Quickstep) return false;
    s.threats = {};
    if (DodgeRules::Evaluate(s).direction != front) return false;
    choices[1].feasible = false;
    if (DodgeRules::Evaluate(s).direction != left) return false;
    for (auto& c : choices) c.feasible = false;
    result = DodgeRules::Evaluate(s);
    return result.outcome == DodgeOutcome::Quickstep && !result.direction && result.motion.protectedSeconds > 0;
}
inline bool DodgeEligibility() {
    std::array choice{DodgeCandidate{{1,0,0},true,false,2,0}};
    std::array threat{DodgeThreat{1,2,1,7,DodgeThreatKind::Vertical}};
    DodgeSnapshot s{false,false,true,threat,choice};
    if (DodgeRules::Evaluate(s).outcome != DodgeOutcome::Airborne) return false;
    s.grounded = true; s.staggered = true;
    if (DodgeRules::Evaluate(s).outcome != DodgeOutcome::Staggered) return false;
    s.staggered = false; s.complete = false;
    if (DodgeRules::Evaluate(s).outcome != DodgeOutcome::Invalid) return false;
    s.complete = true; threat[0].action = 0;
    if (DodgeRules::Evaluate(s).outcome != DodgeOutcome::Invalid) return false;
    threat[0].action = 7; choice[0].direction.x = 5;
    if (DodgeRules::Evaluate(s).outcome != DodgeOutcome::Invalid) return false;
    choice[0].direction.x = 1; choice[0].separationMeters = std::numeric_limits<double>::quiet_NaN();
    return DodgeRules::Evaluate(s).outcome == DodgeOutcome::Invalid;
}
}
