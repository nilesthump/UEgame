#pragma once
#include "experiment/Goblin/GoblinRules.h"
#include <limits>
#include <numbers>

namespace experiment::checks {
inline bool GoblinSharedTarget() {
    const SphericalFrame frame{{5,6,7},10,{1,0,0},{0,1,0},{0,0,1},{0,1,0},{1,0,0}};
    EncounterObservation sample{frame,{5,6,17},{15,6,7},5*std::numbers::pi,true,true,0};
    GoblinTargetCursor child;
    if (GoblinRules::EvaluateTarget(child,sample) != child) return false;
    sample.directedSerial = 1;
    const auto player = GoblinRules::EvaluateTarget(child,sample);
    if (!player || player->target != EncounterTarget::Player || player->revision != 2 ||
        GoblinRules::EvaluateTarget(*player,sample)) return false;
    sample.playerMeters = {150,6,7}; // same angle, greater height
    sample.directedSerial = 2;
    const auto again = GoblinRules::EvaluateTarget(*player,sample);
    if (!again || again->revision != 2 || again->lastDirected != 2) return false;
    sample.playerMeters = {15,6,6.99};
    sample.directedSerial = 3;
    const auto back = GoblinRules::EvaluateTarget(*again,sample);
    if (!back || back->target != EncounterTarget::Child || back->revision != 3) return false;
    sample.directedSerial = 4;
    const auto outside = GoblinRules::EvaluateTarget(*back,sample);
    if (!outside || outside->revision != 3 || outside->lastDirected != 4) return false;
    sample.directedSerial = 0;
    sample.playerMeters = {5,6,17};
    if (GoblinRules::EvaluateTarget(*outside,sample) != outside) return false;
    sample.childAlive = false;
    const auto idle = GoblinRules::EvaluateTarget(*outside,sample);
    if (!idle || idle->target != EncounterTarget::None) return false;
    sample.directedSerial = 5;
    const auto pulled = GoblinRules::EvaluateTarget(*idle,sample);
    if (!pulled || pulled->target != EncounterTarget::Player || pulled->revision != 5) return false;
    sample.directedSerial = 6;
    sample.playerMeters = frame.centerMeters;
    return !GoblinRules::EvaluateTarget(*pulled,sample);
}

inline bool GoblinActionCadence() {
    using Kind = DodgeThreatKind;
    GoblinObservation sample{true,true,false,true,0,0,PickupMode::Held,false,true,2,{false,2}};
    auto is = [&](GoblinAction action, Kind kind = Kind::Horizontal) {
        const auto result = GoblinRules::EvaluateBehavior(sample);
        return result && result->action == action && (action != GoblinAction::Strike || result->kind == kind);
    };
    if (!is(GoblinAction::Strike) ||
        GoblinRules::ResolveAttack(sample.cadence,Kind::Horizontal,false,2,3) != sample.cadence ||
        GoblinRules::ResolveAttack(sample.cadence,Kind::Vertical,true,2,3)) return false;
    const auto next = GoblinRules::ResolveAttack(sample.cadence,Kind::Horizontal,true,2,3);
    if (!next || *next != GoblinCadence{true,5}) return false;
    sample.cadence = *next;
    if (!is(GoblinAction::Wait)) return false;
    sample.now = 5;
    if (!is(GoblinAction::Strike,Kind::Vertical)) return false;
    sample.attacking = true;
    sample.meleeInReach = false;
    if (!is(GoblinAction::Wait)) return false;
    sample.attacking = false;
    if (!is(GoblinAction::Pursue)) return false;
    sample.pickup = PickupMode::Seeking;
    sample.launch = 1;
    if (!is(GoblinAction::Wait)) return false;
    sample.settledLanding = 1;
    sample.alive = false;
    if (!is(GoblinAction::Wait)) return false;
    sample.alive = true;
    if (!is(GoblinAction::ApproachClub)) return false;
    sample.pickupInReach = true;
    if (!is(GoblinAction::Pickup)) return false;
    sample.meleeInReach = true;
    sample.pickup = PickupMode::Unarmed;
    if (!is(GoblinAction::Strike,Kind::Unarmed) ||
        GoblinRules::ResolveAttack(*next,Kind::Unarmed,true,5,3) != GoblinCadence{true,8}) return false;
    sample.hasTarget = false;
    if (!is(GoblinAction::Wait)) return false;
    sample.settledLanding = 2;
    return !GoblinRules::EvaluateBehavior(sample);
}

inline bool GoblinPickupProgress() {
    GoblinPickupCursor c;
    PickupObservation sample{1,2,.1,2,4,1,PickupPath::PendingBuild,false,false};
    auto update = [&](double now, PickupMode mode) {
        sample.now = now;
        const auto next = GoblinRules::EvaluatePickupProgress(c,sample);
        if (!next) return false;
        c = *next;
        return c.mode == mode;
    };
    if (!update(1,PickupMode::Held)) return false; // landing not settled
    sample.mayPursue = true;
    if (!update(2,PickupMode::Seeking) || c.attempt != 1) return false;
    sample.path = PickupPath::Reachable;
    sample.separationMeters = 1.4;
    if (!update(3,PickupMode::Seeking) || c.progressAt != 3) return false;
    // Neither a route rebuild nor repeated TryAttach refusal is progress.
    sample.obstacleRevision = 2;
    if (!update(4,PickupMode::Seeking) || !update(5,PickupMode::Unarmed) || c.retryAt != 9) return false;
    if (!update(6,PickupMode::Unarmed)) return false;
    sample.obstacleRevision = 3;
    sample.mayPursue = false;
    if (!update(7,PickupMode::Unarmed)) return false; // punch still active
    sample.mayPursue = true;
    sample.path = PickupPath::NoPath;
    if (!update(8,PickupMode::Unarmed) || c.attempt != 1 || c.retryAt != 12) return false;
    sample.path = PickupPath::PendingBuild;
    if (!update(12,PickupMode::Unarmed)) return false;
    sample.path = PickupPath::Reachable;
    if (!update(13,PickupMode::Seeking) || c.attempt != 2) return false;
    sample.path = PickupPath::NoPath;
    if (!update(14,PickupMode::Unarmed)) return false;
    sample.obstacleRevision = 4;
    sample.path = PickupPath::Reachable;
    if (!update(15,PickupMode::Seeking) || c.attempt != 3) return false;
    sample.holding = true;
    if (!update(16,PickupMode::Held) || c.attempt != 3) return false;
    sample.now = std::numeric_limits<double>::quiet_NaN();
    return !GoblinRules::EvaluatePickupProgress(c,sample);
}

inline bool GoblinRouteIdentity() {
    const GoblinRouteKey active{8,0,3,4,5,6,7,8};
    if (!GoblinRules::MatchesRoute(active,active) || GoblinRules::MatchesRoute({},{})) return false;
    for (auto field : {&GoblinRouteKey::run,&GoblinRouteKey::recovery,&GoblinRouteKey::entity,
                       &GoblinRouteKey::binding,&GoblinRouteKey::goal,&GoblinRouteKey::serial,
                       &GoblinRouteKey::navRevision,&GoblinRouteKey::navEpoch}) {
        auto stale = active;
        ++(stale.*field);
        if (GoblinRules::MatchesRoute(active,stale)) return false;
    }
    return true;
}
}
