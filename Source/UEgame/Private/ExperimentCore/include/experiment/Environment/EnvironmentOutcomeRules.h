#pragma once

#include "experiment/Environment/EnvironmentGeometry.h"

namespace experiment {

struct EnvironmentDamage {
    EnvironmentRegionId source;
    std::uint64_t spatialRevision{};
    Vec3d rootLocalMeters;
    double first{}, last{}, severity{};
    bool operator==(const EnvironmentDamage&) const = default;
};
struct EnvironmentOutcomeKey {
    std::uint64_t run{}, recovery{}, epoch{}, revision{}, token{};
    bool operator==(const EnvironmentOutcomeKey&) const = default;
};
struct EnvironmentOutcome {
    EnvironmentOutcomeKey key;
    EnvironmentClock clock;
    std::uint64_t spatialRevision{};
    std::vector<EnvironmentFuel> materials;
    std::vector<EnvironmentDamage> history;
    std::vector<EnvironmentRegionId> blocked;
};
struct EnvironmentRevisitPlan {
    EnvironmentClock clock{0,RainSchedule::None,0};
    std::vector<EnvironmentFuel> preserved;
    std::vector<EnvironmentRegionId> retired;
    // The original sample lies on actually burnt material. Never use a swept
    // envelope, a fireball radius or a reconstructed old actor as its origin.
    struct Growth {
        Vec3d rootLocalMeters;
        double severity{}, shootFuel{};
        bool deadwood{};
    };
    std::vector<Growth> growth;
};

class EnvironmentOutcomeRules {
public:
    [[nodiscard]] static bool RecordDamage(std::vector<EnvironmentDamage>&, const EnvironmentDamage&,
                                           double cellMeters);
    [[nodiscard]] static std::optional<EnvironmentRevisitPlan> BuildRevisitPlan(
        const EnvironmentOutcome&, EnvironmentOutcomeKey expected, double shootFuel, double cellMeters);
};

}
