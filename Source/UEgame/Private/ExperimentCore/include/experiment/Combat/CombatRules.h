#pragma once
#include "experiment/Session/ExperimentSession.h"
#include "experiment/Spherical/SphericalMath.h"
#include <compare>
#include <span>

namespace experiment {
enum class CombatRole { Player, Child, Goblin, StoryParticipant };
enum class CombatMove { Sword, Club, Punch, Fireball, Rock };
struct CombatEntityKey {
    RunId run{};
    std::uint64_t entity{}, generation{};
    auto operator<=>(const CombatEntityKey&) const = default;
};
struct CombatActionKey {
    CombatEntityKey source;
    std::uint64_t serial{};
    auto operator<=>(const CombatActionKey&) const = default;
};
struct CombatantState {
    CombatEntityKey key;
    CombatRole role{};
    std::uint64_t revision{};
    double health{};
};
struct ActiveAttack {
    CombatActionKey key;
    CombatMove move{};
    std::span<const CombatEntityKey> damaged;
};
struct ContactOccurrence {
    RunId run{};
    std::uint64_t step{}, order{};
    double seconds{};
    bool operator==(const ContactOccurrence&) const = default;
};
struct DodgeAtContact {
    ContactOccurrence when;
    CombatEntityKey player;
    bool protectedNow{};
};
struct BodyContact {
    CombatActionKey action;
    CombatEntityKey target;
};
struct BladeContact {
    CombatActionKey sword, club;
};
struct CombatGroupSnapshot {
    ContactOccurrence when;
    DodgeAtContact protection;
    std::span<const CombatantState> roster;
    std::size_t requiredCount{};
    std::span<const ActiveAttack> active;
    std::span<const BodyContact> bodies;
    std::span<const BladeContact> blades;
    double clubDamage{}, punchDamage{};
};
struct DamagePlan {
    BodyContact hit;
    double amount{};
};
struct CombatPlan {
    std::vector<BladeContact> parries;
    std::vector<DamagePlan> damage;
};
struct LandingSnapshot {
    std::uint64_t launchSerial{}, activeSerial{}, consumedSerial{};
    Vec3d incomingMetersPerSecond, up;
    double safeSpeed{}, damagePerExcessSpeed{};
};
enum class ImpactSurface { Boundary, Body, Story, Ground, Wood };
struct ProjectileContact {
    double distanceMeters{};
    ImpactSurface surface{};
    std::uint64_t entity{}, component{};
};
enum class FlightOutcome { Advance, Expire, Absorbed, Explode, PhysicalImpact };
struct ProjectileAdvance {
    FlightOutcome outcome{};
    double distanceMeters{};
    std::optional<ProjectileContact> contact;
};

class CombatRules {
public:
    [[nodiscard]] static std::optional<ActionKind> PlayerMethod(CombatMove move) noexcept;
    // nullopt denotes invalid/incomplete evidence. A valid empty plan is a
    // resolved group with no accepted hits, including a protected contact.
    [[nodiscard]] static std::optional<CombatPlan> ResolveGroup(const CombatGroupSnapshot&);
    [[nodiscard]] static std::optional<double> EvaluateLanding(const LandingSnapshot&) noexcept;
    [[nodiscard]] static std::optional<ProjectileAdvance> FirstImpact(CombatMove move,
        double travelledMeters,double endMeters,double rangeMeters,double groupToleranceMeters,
        std::span<const ProjectileContact> verifiedContacts) noexcept;
};
}
