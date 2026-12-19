#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace experiment {

enum class RainSchedule { Rescue, None };
enum class IgnitionSource { Fireball, Flame };
enum class FuelKind { Grass, Wood, Stump, Log };
struct EnvironmentClock {
    double seconds{};
    RainSchedule schedule{RainSchedule::Rescue};
    unsigned rainEvents{};
    bool operator==(const EnvironmentClock&) const = default;
};

struct EnvironmentPolicy {
    double drySeconds{30.0}, rainDecay{0.006}, growthPerSecond{0.5}, ignitionStrength{0.55};
    double maxStepSeconds{0.05};
    bool operator==(const EnvironmentPolicy&) const = default;
};

struct EnvironmentRegionId {
    std::uint64_t lineage{}, region{};
    bool operator==(const EnvironmentRegionId&) const = default;
};

struct EnvironmentFuel {
    EnvironmentRegionId id;
    FuelKind kind{};
    // capacity, remaining and rate are extensive. Splitting preserves the
    // residual lifetime and all intensive quantities (including wetness).
    double capacity{}, remaining{}, rate{}, intensity{}, wetness{}, charred{};
    IgnitionSource source{};
    bool operator==(const EnvironmentFuel&) const = default;
};

struct EnvironmentIgnition {
    EnvironmentRegionId target;
    IgnitionSource source{};
};

struct EnvironmentSealing {
    double rescueEnd{};
    bool pendingInput{}, pendingTransaction{}, unresolvedMotion{};
};

class EnvironmentRules {
public:
    [[nodiscard]] static bool Valid(const EnvironmentPolicy&) noexcept;
    [[nodiscard]] static bool Valid(const EnvironmentClock&) noexcept;
    [[nodiscard]] static bool Valid(const EnvironmentFuel&) noexcept;
    [[nodiscard]] static double RainCap(double seconds) noexcept;
    [[nodiscard]] static bool CanIgnite(const EnvironmentClock&, const EnvironmentFuel&, IgnitionSource) noexcept;
    // Validate the entire frozen batch before making the first change.
    [[nodiscard]] static std::optional<std::size_t> EvaluateIgnitions(
        const EnvironmentClock&, const EnvironmentPolicy&, std::span<EnvironmentFuel>,
        std::span<const EnvironmentIgnition>);
    [[nodiscard]] static std::optional<double> NextBoundary(
        const EnvironmentClock&, const EnvironmentPolicy&, std::span<const EnvironmentFuel>, double end,
        bool motionPending = true) noexcept;
    [[nodiscard]] static bool Integrate(EnvironmentClock&, const EnvironmentPolicy&,
                                        std::span<EnvironmentFuel>, double end) noexcept;
    [[nodiscard]] static bool CanSealOldEra(const EnvironmentClock&, const EnvironmentSealing&,
                                          std::span<const EnvironmentFuel>) noexcept;
};

}
