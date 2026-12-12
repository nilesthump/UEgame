#pragma once
#include "../Session/SettlementChecks.h"

namespace experiment::checks {
inline bool CheckpointTerminalChecks() {
    constexpr RunId run = 403;
    auto session = ReadySession(run);
    const auto playable = session.CaptureCheckpoint({run, 0, 1});
    const SessionRestoreKey rollback{{run, 0, 1}, 1, 17};
    if (!playable || session.ValidateUnpublishedTerminalRecovery(*playable, rollback) ||
        session.EndForTechnicalFault({0, 0}) || !session.EndForTechnicalFault({25, 30}) ||
        session.EndForTechnicalFault({26, 31})) return false;

    const auto ended = session.CaptureCheckpoint({run, 0, 2});
    if (!ended || !ended->state.technicallyEndedAt || ended->state.rescueResult ||
        session.CommitCheckpointRestore(*playable, rollback) ||
        session.CommitUnpublishedTerminalRecovery(*ended, {ended->source, 1, 18})) return false;
    ExperimentSession fresh(run);
    const SessionRestoreKey ending{ended->source, 1, 18};
    auto corrupt = *ended;
    corrupt.state.technicallyEndedAt = ExperimentMoment{0, 0};
    if (fresh.ValidateCheckpoint(corrupt, ending) || !fresh.CommitCheckpointRestore(*ended, ending) ||
        fresh.ActivateRecoveredCheckpoint(ending).accepted || fresh.EndForTechnicalFault({26, 31})) return false;

    if (!session.CommitUnpublishedTerminalRecovery(*playable, rollback) ||
        session.View().phase != ExperimentPhase::Rescue ||
        session.NotifyActionUsed({{run, 70, {26, 31}, 1}, 5, ActionKind::Magic}) ||
        !session.ActivateRecoveredCheckpoint(rollback).accepted ||
        session.NotifyActionUsed({{run, 70, {26, 31}, 0}, 5, ActionKind::Magic})) return false;
    auto normal = ReadySession(run);
    auto loss = Settle(normal, 5, 1, true, false, false);
    return loss.accepted && normal.View().phase == ExperimentPhase::Ended && !normal.EndForTechnicalFault({26, 31});
}
}
