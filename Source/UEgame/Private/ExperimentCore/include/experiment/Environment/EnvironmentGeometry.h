#pragma once

#include "experiment/Environment/EnvironmentRules.h"
#include "experiment/Spherical/SphericalMath.h"
#include <array>
#include <functional>

namespace experiment {

// Positions and signed gaps use meters in a single frozen frame.
using CoverageFace = std::array<std::uint32_t,3>;
struct EnvironmentCoverage {
    std::vector<Vec3d> points;
    std::vector<CoverageFace> faces;
};
struct FlameVolume {
    Vec3d center;
    double radius{};
};
struct ContactPrefixResult {
    bool hit{};
    double alpha{};
};
struct EnvironmentPartition {
    std::vector<EnvironmentFuel> retained;
    double removedRemaining{};
};
struct RetainedCoverage {
    EnvironmentRegionId target;
    double volume{};
};

class EnvironmentGeometry {
public:
    // One radial volume per physical anchor, independent of particle state.
    [[nodiscard]] static std::optional<std::vector<FlameVolume>> BuildFlameVolumes(
        std::span<const Vec3d> anchors, Vec3d worldCenter, double intensity, double reach);
    [[nodiscard]] static std::optional<double> Volume(const EnvironmentCoverage&) noexcept;
    [[nodiscard]] static std::optional<double> Gap(const FlameVolume&, const EnvironmentCoverage&) noexcept;
    // The immutable local hull was already validated by Volume at capture.
    [[nodiscard]] static std::optional<double> GapOnFrozenHull(
        const FlameVolume&, const EnvironmentCoverage&) noexcept;
    // The sampler evaluates BOTH transforms at alpha, including flame size.
    // bound is a conservative relative travel bound per unit alpha.
    [[nodiscard]] static std::optional<ContactPrefixResult> FindContactPrefix(
        const std::function<std::optional<double>(double)>& sample, double bound, double tolerance);
    // B08 supplies actual intersections after burn and before blade removal.
    [[nodiscard]] static std::optional<EnvironmentPartition> PartitionCoverage(
        const EnvironmentFuel&, double afterBurnVolume, std::span<const RetainedCoverage>,
        double relativeTolerance = 1.e-7);
};
}
