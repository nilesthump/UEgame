#pragma once
#include "experiment/Spherical/SphericalMath.h"
#include <cstdint>
#include <span>

namespace experiment {
enum class AttackAxis { Swing, Projectile };
struct GoblinReference {
    std::uint64_t entity{}, generation{};
    Vec3d positionMeters;
    bool alive{};
};
struct DirectionSnapshot {
    SphericalFrame frame;
    Vec3d sourceMeters, aim;
    AttackAxis axis{};
    double thresholdRadians{};
    std::span<const GoblinReference> roster;
    std::size_t requiredCount{};
};
class AttackDirectionRules {
public:
    // No range or visibility test. nullopt means incomplete or invalid evidence,
    // distinct from a complete encounter with no living target inside the cone.
    [[nodiscard]] static std::optional<bool> EvaluateTowardGoblin(const DirectionSnapshot&) noexcept;
};

}
