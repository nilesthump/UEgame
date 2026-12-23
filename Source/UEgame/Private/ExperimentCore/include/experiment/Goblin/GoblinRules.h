#pragma once
#include "experiment/Spherical/SphericalMath.h"
#include "experiment/Player/DodgeRules.h"
#include <cstdint>

namespace experiment {

enum class EncounterTarget { Child, Player, None };
struct GoblinTargetCursor {
    EncounterTarget target{EncounterTarget::Child};
    std::uint64_t revision{1}, lastDirected{};
    bool operator==(const GoblinTargetCursor&) const = default;
};
struct EncounterObservation {
    SphericalFrame frame;
    Vec3d eventMeters, playerMeters;
    double leaveMeters{};
    bool childAlive{}, playerAlive{};
    // Zero for an ordinary pre-movement observation. Nonzero serials come only
    // from CombatWorld's ordered player execution callback for this binding.
    std::uint64_t directedSerial{};
};

enum class PickupMode { Held, Seeking, Unarmed };
enum class PickupPath { Unknown, PendingBuild, Reachable, NoPath };
struct GoblinPickupCursor {
    PickupMode mode{};
    std::uint64_t attempt{}, obstacleRevision{};
    double bestMeters{}, progressAt{}, retryAt{};
    bool operator==(const GoblinPickupCursor&) const = default;
};
struct PickupObservation {
    double now{}, separationMeters{}, minimumProgressMeters{}, stallSeconds{}, retrySeconds{};
    std::uint64_t obstacleRevision{};
    PickupPath path{};
    bool holding{}, mayPursue{};
};

enum class GoblinAction { Wait, Pursue, ApproachClub, Pickup, Strike };
struct GoblinDecision {
    GoblinAction action{};
    DodgeThreatKind kind{};
};
struct GoblinCadence {
    bool nextVertical{};
    double eligibleAt{};
    bool operator==(const GoblinCadence&) const = default;
};
struct GoblinObservation {
    bool alive{}, grounded{}, attacking{}, hasTarget{};
    std::uint64_t launch{}, settledLanding{};
    PickupMode pickup{};
    bool pickupInReach{}, meleeInReach{};
    double now{};
    GoblinCadence cadence;
};

struct GoblinRouteKey {
    std::uint64_t run{}, recovery{}, entity{}, binding{}, goal{}, serial{}, navRevision{}, navEpoch{};
    bool operator==(const GoblinRouteKey&) const = default;
};

class GoblinRules {
public:
    [[nodiscard]] static std::optional<GoblinTargetCursor> EvaluateTarget(
        GoblinTargetCursor current, const EncounterObservation&) noexcept;
    [[nodiscard]] static std::optional<GoblinPickupCursor> EvaluatePickupProgress(
        GoblinPickupCursor current, const PickupObservation&) noexcept;
    [[nodiscard]] static std::optional<GoblinDecision> EvaluateBehavior(const GoblinObservation&) noexcept;
    [[nodiscard]] static std::optional<GoblinCadence> ResolveAttack(
        GoblinCadence, DodgeThreatKind, bool accepted, double now, double minimumInterval) noexcept;
    [[nodiscard]] static bool MatchesRoute(const GoblinRouteKey& active, const GoblinRouteKey& response) noexcept;
};
}
