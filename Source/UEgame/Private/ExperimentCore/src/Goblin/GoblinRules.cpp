#include "experiment/Goblin/GoblinRules.h"
#include <cmath>
#include <limits>

namespace experiment {
namespace {
bool Nonnegative(double x) noexcept { return std::isfinite(x) && x >= 0; }
bool Positive(double x) noexcept { return std::isfinite(x) && x > 0; }
constexpr auto Last = std::numeric_limits<std::uint64_t>::max();
}

std::optional<GoblinTargetCursor> GoblinRules::EvaluateTarget(
    GoblinTargetCursor current, const EncounterObservation& sample) noexcept {
    if (!current.revision || current.target > EncounterTarget::None ||
        !Positive(sample.leaveMeters) ||
        (sample.directedSerial && sample.directedSerial <= current.lastDirected)) return {};
    const auto event = SphericalMath::TryProject(sample.frame, sample.eventMeters, {});
    const auto player = SphericalMath::TryProject(sample.frame, sample.playerMeters, {});
    if (!event || !player) return {};
    const auto a = event->unitNormal, b = player->unitNormal;
    const double sine = std::hypot(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x);
    const double cosine = a.x*b.x + a.y*b.y + a.z*b.z;
    const double distance = sample.frame.radiusMeters * std::atan2(sine, cosine);
    if (!Nonnegative(distance)) return {};

    // Only a new direction fact can pull a disengaged group. Evaluate the
    // distance first so an outside attack never briefly publishes Player.
    const bool pursue = sample.playerAlive && distance <= sample.leaveMeters &&
        (current.target == EncounterTarget::Player || sample.directedSerial);
    const auto target = pursue ? EncounterTarget::Player :
        (sample.childAlive ? EncounterTarget::Child : EncounterTarget::None);
    if (target != current.target) {
        if (current.revision == Last) return {};
        current.target = target;
        ++current.revision;
    }
    if (sample.directedSerial) current.lastDirected = sample.directedSerial;
    return current;
}

std::optional<GoblinPickupCursor> GoblinRules::EvaluatePickupProgress(
    GoblinPickupCursor current, const PickupObservation& sample) noexcept {
    if (!Nonnegative(sample.now) || !Nonnegative(sample.separationMeters) ||
        !Positive(sample.minimumProgressMeters) || !Positive(sample.stallSeconds) ||
        !Positive(sample.retrySeconds) || !sample.obstacleRevision ||
        sample.path > PickupPath::NoPath || current.mode > PickupMode::Unarmed ||
        !Nonnegative(current.bestMeters) || !Nonnegative(current.progressAt) ||
        !Nonnegative(current.retryAt) || sample.now < current.progressAt ||
        (current.mode != PickupMode::Held && (!current.attempt || !current.obstacleRevision))) return {};
    if (sample.holding) {
        GoblinPickupCursor held;
        held.attempt = current.attempt;
        return held;
    }
    if (!sample.mayPursue) return current;
    const bool retry = current.mode == PickupMode::Unarmed;
    if (retry && sample.now < current.retryAt &&
        current.obstacleRevision == sample.obstacleRevision) return current;
    if (retry && sample.path != PickupPath::Reachable) {
        // Failed rechecks leave fists available. Do not restart pursuit until
        // there is a verified approach or an unobstructed pickup opportunity.
        if (sample.path == PickupPath::NoPath) {
            current.obstacleRevision = sample.obstacleRevision;
            current.retryAt = sample.now + sample.retrySeconds;
            if (!Positive(current.retryAt)) return {};
        }
        return current;
    }
    if (current.mode != PickupMode::Seeking) {
        if (current.attempt == Last) return {};
        current = {PickupMode::Seeking, current.attempt + 1, sample.obstacleRevision,
            sample.separationMeters, sample.now, 0};
    }
    // Replanning, repeated pickup requests and rejection never reset the clock.
    if (current.bestMeters - sample.separationMeters >= sample.minimumProgressMeters) {
        current.bestMeters = sample.separationMeters;
        current.progressAt = sample.now;
    }
    if (sample.path == PickupPath::NoPath || sample.now - current.progressAt >= sample.stallSeconds) {
        current.mode = PickupMode::Unarmed;
        current.obstacleRevision = sample.obstacleRevision;
        current.retryAt = sample.now + sample.retrySeconds;
        if (!Positive(current.retryAt)) return {};
    }
    return current;
}

std::optional<GoblinDecision> GoblinRules::EvaluateBehavior(const GoblinObservation& sample) noexcept {
    if (!Nonnegative(sample.now) || !Nonnegative(sample.cadence.eligibleAt) ||
        sample.settledLanding > sample.launch || sample.pickup > PickupMode::Unarmed) return {};
    if (!sample.alive || !sample.hasTarget || sample.attacking || !sample.grounded ||
        sample.launch != sample.settledLanding) return GoblinDecision{};
    if (sample.pickup == PickupMode::Seeking)
        return GoblinDecision{sample.pickupInReach ? GoblinAction::Pickup : GoblinAction::ApproachClub};
    if (!sample.meleeInReach) return GoblinDecision{GoblinAction::Pursue};
    if (sample.now < sample.cadence.eligibleAt) return GoblinDecision{};
    const auto kind = sample.pickup == PickupMode::Unarmed ? DodgeThreatKind::Unarmed :
        (sample.cadence.nextVertical ? DodgeThreatKind::Vertical : DodgeThreatKind::Horizontal);
    return GoblinDecision{GoblinAction::Strike, kind};
}

std::optional<GoblinCadence> GoblinRules::ResolveAttack(
    GoblinCadence current, DodgeThreatKind kind, bool accepted, double now, double minimumInterval) noexcept {
    if (!Nonnegative(current.eligibleAt) || !Nonnegative(now) || !Positive(minimumInterval) ||
        kind > DodgeThreatKind::Unarmed) return {};
    if (!accepted) return current;
    if (now < current.eligibleAt || !Positive(now + minimumInterval)) return {};
    if (kind != DodgeThreatKind::Unarmed) {
        if ((kind == DodgeThreatKind::Vertical) != current.nextVertical) return {};
        current.nextVertical = !current.nextVertical;
    }
    current.eligibleAt = now + minimumInterval;
    return current;
}

bool GoblinRules::MatchesRoute(const GoblinRouteKey& active, const GoblinRouteKey& response) noexcept {
    return active.run && active.entity && active.binding && active.goal && active.serial &&
        active.navRevision && active.navEpoch && active == response;
}
}
