#include "experiment/Environment/EnvironmentOutcomeRules.h"
#include <algorithm>
#include <cmath>

namespace experiment {
namespace {
bool SameCell(Vec3d a, Vec3d b, double cell) {
    return std::floor(a.x/cell)==std::floor(b.x/cell) && std::floor(a.y/cell)==std::floor(b.y/cell) &&
           std::floor(a.z/cell)==std::floor(b.z/cell);
}
bool ValidDamage(const EnvironmentDamage& damage) {
    const auto p = damage.rootLocalMeters;
    return damage.source.lineage && damage.source.region && damage.spatialRevision &&
        std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
        damage.first >= 0 && damage.last > damage.first && std::isfinite(damage.last) &&
        damage.severity > 0 && damage.severity <= 1;
}
}

bool EnvironmentOutcomeRules::RecordDamage(std::vector<EnvironmentDamage>& history,
                                            const EnvironmentDamage& sample, double cellMeters) {
    if (!ValidDamage(sample) || !(cellMeters > 0) || !std::isfinite(cellMeters)) return false;
    for (auto& old : history) {
        if (old.spatialRevision != sample.spatialRevision) return false;
        if (old.source == sample.source && SameCell(old.rootLocalMeters,sample.rootLocalMeters,cellMeters)) {
            old.first = std::min(old.first,sample.first);
            old.last = std::max(old.last,sample.last);
            old.severity = std::max(old.severity,sample.severity);
            return true;
        }
    }
    history.push_back(sample);
    return true;
}

std::optional<EnvironmentRevisitPlan> EnvironmentOutcomeRules::BuildRevisitPlan(
    const EnvironmentOutcome& old, EnvironmentOutcomeKey expected, double shootFuel, double cellMeters) {
    if (expected != old.key || !expected.run || !expected.epoch || !expected.revision || !expected.token ||
        !old.spatialRevision || !EnvironmentRules::CanSealOldEra(old.clock,{},old.materials) ||
        !(shootFuel > 0) || !std::isfinite(shootFuel) || !(cellMeters > 0) || !std::isfinite(cellMeters)) return {};
    EnvironmentRevisitPlan plan;
    for (std::size_t i = 0; i < old.materials.size(); ++i) {
        auto fuel = old.materials[i];
        for (std::size_t j = 0; j < i; ++j) if (old.materials[j].id == fuel.id) return {};
        if (fuel.kind == FuelKind::Log) plan.retired.push_back(fuel.id);
        else {
            fuel.wetness = 0;
            plan.preserved.push_back(fuel);
        }
    }
    for (auto id : old.blocked)
        if (std::find(plan.retired.begin(),plan.retired.end(),id) == plan.retired.end()) return {};
    for (const auto& mark : old.history) {
        if (!ValidDamage(mark) || mark.spatialRevision != old.spatialRevision || mark.last > old.clock.seconds) return {};
        const auto it = std::find_if(plan.growth.begin(),plan.growth.end(),[&](const auto& item) {
            return SameCell(item.rootLocalMeters,mark.rootLocalMeters,cellMeters);
        });
        if (it == plan.growth.end())
            plan.growth.push_back({mark.rootLocalMeters,mark.severity,shootFuel,mark.severity >= 0.5});
        else {
            it->severity = std::max(it->severity,mark.severity);
            it->deadwood = it->severity >= 0.5;
        }
    }
    return plan;
}
}
