#pragma once
#include "experiment/Spherical/SphericalMath.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>

namespace experiment {

enum class DodgeThreatKind { Horizontal, Vertical, Unarmed };
struct DodgeThreat {
    std::uint64_t run{}, source{}, generation{}, action{};
    DodgeThreatKind kind{};
};
struct DodgeCandidate {
    Vec3d direction;
    bool feasible{}, crossesSweep{};
    double separationMeters{};
    unsigned priority{};
};
struct DodgeSnapshot {
    bool grounded{}, staggered{}, complete{};
    std::span<const DodgeThreat> threats;
    std::span<const DodgeCandidate> candidates;
};
struct DodgeMotion {
    double meters{}, movementSeconds{}, protectedSeconds{};
};
struct DodgeParams {
    DodgeMotion quickstep{2.1,.19,.17}, roll{3.0,.34,.27};
    double separationToleranceMeters{.001};
};
enum class DodgeOutcome { Invalid, Airborne, Staggered, Quickstep, Roll };
struct DodgeDecision {
    DodgeOutcome outcome{DodgeOutcome::Invalid};
    std::optional<Vec3d> direction;
    DodgeMotion motion;
};

class DodgeRules {
public:
    [[nodiscard]] static DodgeDecision Evaluate(const DodgeSnapshot& s, const DodgeParams& p = {}) noexcept {
        const auto validMotion = [](DodgeMotion v) {
            return std::isfinite(v.meters) && v.meters > 0 && std::isfinite(v.movementSeconds) &&
                v.movementSeconds > 0 && std::isfinite(v.protectedSeconds) && v.protectedSeconds > 0;
        };
        if (!s.complete || s.candidates.empty() || !validMotion(p.quickstep) || !validMotion(p.roll) ||
            !std::isfinite(p.separationToleranceMeters) || p.separationToleranceMeters < 0) return {};
        bool onlyHorizontal = !s.threats.empty();
        for (const auto& t : s.threats) {
            if (!t.run || !t.source || !t.action || (t.kind != DodgeThreatKind::Horizontal &&
                t.kind != DodgeThreatKind::Vertical && t.kind != DodgeThreatKind::Unarmed)) return {};
            onlyHorizontal &= t.kind == DodgeThreatKind::Horizontal;
        }
        for (std::size_t i = 0; i < s.candidates.size(); ++i) {
            const auto& c = s.candidates[i];
            const auto v = c.direction;
            const double norm = v.x*v.x + v.y*v.y + v.z*v.z;
            if (!std::isfinite(norm) || std::abs(norm-1.) > 1.e-5 ||
                !std::isfinite(c.separationMeters) || c.separationMeters < 0) return {};
            for (std::size_t j = 0; j < i; ++j)
                if (s.candidates[j].priority == c.priority) return {};
        }
        if (!s.grounded) return {DodgeOutcome::Airborne, {}, {}};
        if (s.staggered) return {DodgeOutcome::Staggered, {}, {}};

        // Compare every candidate with the global maximum, so tolerance never makes the result order-dependent.
        const bool canAvoid = std::any_of(s.candidates.begin(),s.candidates.end(),
            [](const auto& c) { return c.feasible && !c.crossesSweep; });
        const auto eligible = [&](const DodgeCandidate& c) {
            return c.feasible && (s.threats.empty() || !canAvoid || !c.crossesSweep);
        };
        double maximum = 0;
        for (const auto& c : s.candidates)
            if (eligible(c)) maximum = std::max(maximum,c.separationMeters);
        const DodgeCandidate* best = nullptr;
        for (const auto& c : s.candidates) {
            if (eligible(c) && (s.threats.empty() || maximum-c.separationMeters <= p.separationToleranceMeters) &&
                (!best || c.priority < best->priority)) best = &c;
        }
        return {onlyHorizontal ? DodgeOutcome::Roll : DodgeOutcome::Quickstep,
            best ? std::optional{best->direction} : std::nullopt, onlyHorizontal ? p.roll : p.quickstep};
    }
};
}
