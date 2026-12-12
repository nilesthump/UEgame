#pragma once

#include "experiment/Session/ExperimentSession.h"
#include <cmath>
#include <optional>

namespace experiment::checkpoint {

// Samples presented to Session use one monotonically increasing timeline per
// active branch. The anchor is the only value expressed in process-local time.
struct CheckpointClockMapping {
    ExperimentMoment processAnchor;
    ExperimentMoment branchAtAnchor;
    [[nodiscard]] std::optional<ExperimentMoment> Map(ExperimentMoment sample) const noexcept {
        const auto advance = [](double current, double anchor, double accumulated) -> std::optional<double> {
            if (!std::isfinite(current) || !std::isfinite(anchor) || !std::isfinite(accumulated) ||
                current < anchor || anchor < 0 || accumulated < 0) return std::nullopt;
            const double value = accumulated + (current - anchor);
            if (!std::isfinite(value)) return std::nullopt;
            return value;
        };
        const auto world = advance(sample.engineWorldSeconds, processAnchor.engineWorldSeconds, branchAtAnchor.engineWorldSeconds);
        const auto real = advance(sample.realSeconds, processAnchor.realSeconds, branchAtAnchor.realSeconds);
        if (!world || !real) return std::nullopt;
        return ExperimentMoment{*world, *real};
    }
};

struct RecoveryTimingLedger {
    std::uint64_t recoveries{};
    double knownDiscardedSeconds{}, knownRecoverySeconds{};
    bool missingInterval{};

    [[nodiscard]] bool IsValid() const noexcept {
        return std::isfinite(knownDiscardedSeconds) && knownDiscardedSeconds >= 0 &&
            std::isfinite(knownRecoverySeconds) && knownRecoverySeconds >= 0;
    }
    // Only the coordinator's live ledger accumulates incidents: loading an older
    // playable snapshot must not rewind these totals.
    [[nodiscard]] bool Add(std::optional<double> discarded, std::optional<double> pause) noexcept {
        const auto valid = [](std::optional<double> value) {
            return !value || (std::isfinite(*value) && *value >= 0);
        };
        if (!IsValid() || !valid(discarded) || !valid(pause) || recoveries == UINT64_MAX) return false;
        const RecoveryTimingLedger next{recoveries + 1, knownDiscardedSeconds + discarded.value_or(0),
            knownRecoverySeconds + pause.value_or(0), missingInterval || !discarded || !pause};
        if (!next.IsValid()) return false;
        *this = next;
        return true;
    }
};
}
