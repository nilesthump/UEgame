#include "experiment/Environment/EnvironmentRules.h"
#include <algorithm>
#include <cmath>

namespace experiment {
namespace {
bool Unit(double value) noexcept { return value >= 0 && value <= 1; }
bool Positive(double value) noexcept { return std::isfinite(value) && value > 0; }
unsigned Events(RainSchedule schedule, double seconds) noexcept {
    if (schedule == RainSchedule::None || seconds < 180) return 0;
    return seconds < 300 ? 1 : 2;
}
}

bool EnvironmentRules::Valid(const EnvironmentPolicy& policy) noexcept {
    // Keeping k <= 1/120 makes the continuous cap/decay envelope composable:
    // once the linear cap binds, it always declines faster than free decay.
    return Positive(policy.drySeconds) && Positive(policy.rainDecay) && policy.rainDecay <= 1.0 / 120.0 &&
        Positive(policy.growthPerSecond) && policy.ignitionStrength > 0 && policy.ignitionStrength <= 1 &&
        Positive(policy.maxStepSeconds);
}

bool EnvironmentRules::Valid(const EnvironmentClock& clock) noexcept {
    return std::isfinite(clock.seconds) && clock.seconds >= 0 &&
        (clock.schedule == RainSchedule::Rescue || clock.schedule == RainSchedule::None) &&
        clock.rainEvents == Events(clock.schedule, clock.seconds);
}

bool EnvironmentRules::Valid(const EnvironmentFuel& fuel) noexcept {
    return fuel.id.lineage && fuel.id.region && Positive(fuel.capacity) && Positive(fuel.rate) &&
        Positive(fuel.capacity / fuel.rate) && fuel.remaining >= 0 && fuel.remaining <= fuel.capacity &&
        Unit(fuel.intensity) && Unit(fuel.wetness) && Unit(fuel.charred) &&
        (fuel.intensity == 0 || fuel.remaining > 0) &&
        (fuel.source == IgnitionSource::Flame || fuel.source == IgnitionSource::Fireball) &&
        (fuel.kind == FuelKind::Grass || fuel.kind == FuelKind::Wood ||
         fuel.kind == FuelKind::Stump || fuel.kind == FuelKind::Log);
}

double EnvironmentRules::RainCap(double seconds) noexcept {
    return std::clamp((300.0 - seconds) / 120.0, 0.0, 1.0);
}

bool EnvironmentRules::CanIgnite(const EnvironmentClock& clock, const EnvironmentFuel& fuel,
                                 IgnitionSource source) noexcept {
    if (!Valid(clock) || !Valid(fuel) || fuel.remaining <= 0 || fuel.intensity > 0 ||
        (source != IgnitionSource::Fireball && source != IgnitionSource::Flame)) return false;
    return clock.rainEvents == 1 ? source == IgnitionSource::Flame : fuel.wetness == 0;
}

std::optional<std::size_t> EnvironmentRules::EvaluateIgnitions(
    const EnvironmentClock& clock, const EnvironmentPolicy& policy, std::span<EnvironmentFuel> fuels,
    std::span<const EnvironmentIgnition> input) {
    if (!Valid(clock) || !Valid(policy)) return {};
    std::vector<unsigned> hits(fuels.size());
    for (const auto& contact : input) {
        if (contact.source != IgnitionSource::Flame && contact.source != IgnitionSource::Fireball) return {};
        bool found = false;
        for (std::size_t i = 0; i < fuels.size(); ++i) {
            if (fuels[i].id != contact.target) continue;
            if (found || !Valid(fuels[i])) return {};
            found = true;
            if (CanIgnite(clock, fuels[i], contact.source))
                hits[i] |= contact.source == IgnitionSource::Fireball ? 1u : 2u;
        }
        if (!found) return {};
    }
    std::size_t count = 0;
    for (std::size_t i = 0; i < fuels.size(); ++i) {
        if (!hits[i]) continue;
        fuels[i].source = hits[i] & 1u ? IgnitionSource::Fireball : IgnitionSource::Flame;
        fuels[i].intensity = clock.rainEvents == 1 ?
            std::min(policy.ignitionStrength, RainCap(clock.seconds)) : policy.ignitionStrength;
        ++count;
    }
    return count;
}

std::optional<double> EnvironmentRules::NextBoundary(const EnvironmentClock& clock, const EnvironmentPolicy& policy,
                                                    std::span<const EnvironmentFuel> fuels, double end,
                                                    bool motionPending) noexcept {
    if (!Valid(clock) || !Valid(policy) || !std::isfinite(end) || end < clock.seconds) return {};
    if (end == clock.seconds) return end;
    if (clock.schedule == RainSchedule::Rescue) {
        for (const double t : {180.0, 300.0, 300.0 + policy.drySeconds})
            if (t > clock.seconds) end = std::min(end, t);
    }
    for (const auto& fuel : fuels) {
        if (!Valid(fuel)) return {};
        if (fuel.intensity == 0) continue;
        motionPending = true;
        const double exhaustion = clock.seconds + fuel.remaining / fuel.rate;
        // Sub-ulp residuals are consumed by the next representable prefix.
        if (exhaustion > clock.seconds) end = std::min(end, exhaustion);
    }
    if (motionPending) end = std::min(end, clock.seconds + policy.maxStepSeconds);
    return end > clock.seconds ? std::optional<double>{end} : std::nullopt;
}

bool EnvironmentRules::Integrate(EnvironmentClock& clock, const EnvironmentPolicy& policy,
                                 std::span<EnvironmentFuel> fuels, double end) noexcept {
    if (!Valid(clock) || !Valid(policy) || !std::isfinite(end) || end < clock.seconds) return false;
    for (const auto& fuel : fuels) if (!Valid(fuel)) return false;
    const bool rescue = clock.schedule == RainSchedule::Rescue;
    for (auto& fuel : fuels) {
        if (fuel.intensity > 0) {
            // The old fire lives only on the left of extinction. No autostart
            // even if a single idle catch-up crosses the entire drying period.
            const double stop = rescue && clock.seconds < 300 ? std::min(end, 300.0) : end;
            const double dt = stop - clock.seconds;
            if (dt > 0) {
                if (stop >= clock.seconds + fuel.remaining / fuel.rate) fuel.remaining = 0;
                else fuel.remaining = std::max(0.0, fuel.remaining - dt * fuel.rate);
                fuel.charred = std::max(fuel.charred, 1.0 - fuel.remaining / fuel.capacity);
                // After drying, the rescue clock keeps running but rain no longer attenuates new fires.
                const double rainTime = rescue ?
                    std::max(0.0, std::min(300.0, stop) - std::max(180.0, clock.seconds)) : 0.0;
                fuel.intensity = std::min(1.0, fuel.intensity + policy.growthPerSecond * (dt - rainTime));
                if (rainTime > 0)
                    fuel.intensity = std::min(fuel.intensity * std::exp(-policy.rainDecay * rainTime), RainCap(stop));
                if (fuel.remaining == 0) fuel.intensity = 0;
            }
        }
        if (rescue && end >= 180) {
            fuel.wetness = end < 300 ? 1.0 : std::max(0.0, 1.0 - (end - 300.0) / policy.drySeconds);
            if (end >= 300 && clock.seconds < 300) fuel.intensity = 0;
        }
    }
    clock.seconds = end;
    clock.rainEvents = Events(clock.schedule, end);
    return true;
}

bool EnvironmentRules::CanSealOldEra(const EnvironmentClock& clock, const EnvironmentSealing& gate,
                                     std::span<const EnvironmentFuel> fuels) noexcept {
    if (!Valid(clock) || clock.rainEvents != 2 || !(gate.rescueEnd >= 0) ||
        !(clock.seconds >= gate.rescueEnd) || gate.pendingInput || gate.pendingTransaction || gate.unresolvedMotion)
        return false;
    for (const auto& fuel : fuels) if (!Valid(fuel) || fuel.intensity > 0) return false;
    return true;
}
}
