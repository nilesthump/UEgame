#pragma once
#include "experiment/Checkpoint/CheckpointClockRules.h"
#include <limits>

namespace experiment::checks {
inline bool CheckpointClockChecks() {
    using namespace checkpoint;
    const CheckpointClockMapping restarted{{2,5000},{180,900}};
    const auto sample = restarted.Map({2.5,5003});
    if (!sample || sample->engineWorldSeconds != 180.5 || sample->realSeconds != 903 ||
        restarted.Map({1,5001}) || restarted.Map({2,4999}) ||
        restarted.Map({2,std::numeric_limits<double>::infinity()})) return false;
    RecoveryTimingLedger history;
    if (!history.Add(7.5,2) || !history.Add(std::nullopt,0.25) || history.recoveries != 2 ||
        history.knownDiscardedSeconds != 7.5 || history.knownRecoverySeconds != 2.25 || !history.missingInterval) return false;
    if (history.Add(-1,1) || history.Add(0,std::numeric_limits<double>::quiet_NaN()) || history.recoveries != 2) return false;
    auto overflow = history;
    overflow.recoveries = UINT64_MAX;
    return !overflow.Add(0,0) && overflow.knownRecoverySeconds == 2.25;
}
}
