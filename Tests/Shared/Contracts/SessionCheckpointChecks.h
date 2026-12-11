#pragma once
#include "../Session/SettlementChecks.h"

namespace experiment::checks {
inline bool SessionCheckpointChecks() {
    constexpr RunId run = 83;
    auto session = ReadySession(run);
    const SessionCaptureKey source{run, 0, 1};
    const SessionRestoreKey restore{source, 1, 5};
    auto point = session.CaptureCheckpoint(source);
    if (!point || !session.ValidateCheckpoint(*point, restore)) return false;
    auto invalid = *point;
    invalid.state.phase = ExperimentPhase::Revisit;
    if (session.CommitCheckpointRestore(invalid, restore)) return false;
    invalid = *point;
    invalid.usedActions.front().actionId = 0;
    if (session.CommitCheckpointRestore(invalid, restore)) return false;
    if (!session.CommitCheckpointRestore(*point, restore) || session.CommitCheckpointRestore(*point, restore) ||
        session.NotifyAftermathObserved({{run, 5, {5,5}, 1}}).accepted ||
        session.ActivateRecoveredCheckpoint({source, 1, 6}).accepted ||
        !session.ActivateRecoveredCheckpoint(restore).accepted || session.ActivateRecoveredCheckpoint(restore).accepted ||
        session.NotifyAftermathObserved({{run, 5, {5,5}}}).accepted ||
        session.NotifyActionUsed({{run, 7, {5,5}, 1}, 1, ActionKind::Magic})) return false;
    const SettlementCompletedFact settled{{run, 8, {10,20}, 1}, 1, true};
    if (session.NotifyBatchSettled(settled, {run,1,true,false,true,true,0}).accepted) return false;
    auto outcome = session.NotifyBatchSettled(settled, {run,1,true,true,true,true,1});
    if (outcome.commands.size() != 2 || session.CaptureCheckpoint({run,1,2}) ||
        !session.TryConsumeEffect(outcome.commands[0]) || !session.TryConsumeEffect(outcome.commands[1])) return false;
    auto old = outcome.commands[1];
    if (!session.NotifySkipReady({run, 9, {12,22}, 1}, old.requestId, SkipMilestone::EnvironmentSettled).accepted)
        return false;
    auto transition = session.CaptureCheckpoint({run,1,2});
    if (!transition) return false;
    SessionRestoreKey resume{transition->source, 2, 7};
    auto wrongClock = *transition;
    *wrongClock.state.rescueResult->elapsedRealSeconds += 1.0;
    if (session.ValidateCheckpoint(wrongClock, resume)) return false;
    if (!session.CommitCheckpointRestore(*transition, resume)) return false;
    auto enabled = session.ActivateRecoveredCheckpoint(resume);
    if (enabled.commands.size() != 1 || enabled.commands[0].kind != EffectKind::ResumeTimeSkip ||
        session.TryConsumeEffect(old) || !session.TryConsumeEffect(enabled.commands[0])) return false;
    auto token = enabled.commands[0].requestId;
    if (session.NotifySkipReady({run, 9, {12,22}, 1}, token, SkipMilestone::EnvironmentSettled).accepted ||
        !session.NotifySkipReady({run, 9, {12,22}, 2}, token, SkipMilestone::EnvironmentSettled).accepted) return false;
    if (!session.NotifySkipReady({run, 10, {13,23}, 2}, token, SkipMilestone::TownPrepared).accepted) return false;
    const auto control = session.NotifySkipReady({run, 11, {14,24}, 2}, token, SkipMilestone::TransitionFinished);
    if (control.commands.size() != 1 || !session.TryConsumeEffect(control.commands.front()) ||
        !session.NotifyControlRestored({run, 12, {15,25}, 2}, token)) return false;
    auto revisit = session.CaptureCheckpoint({run,2,3});
    if (!revisit || !session.ValidateCheckpoint(*revisit, {revisit->source,3,8})) return false;
    revisit->latestFactMoment = ExperimentMoment{10,20};
    if (session.ValidateCheckpoint(*revisit, {revisit->source,3,8})) return false;
    auto ended = ReadySession(run);
    auto failure = Settle(ended, 5, 1, true, false, false);
    for (const auto& cmd : failure.commands) if (!ended.TryConsumeEffect(cmd)) return false;
    auto terminal = ended.CaptureCheckpoint(source);
    ExperimentSession fresh(run);
    return terminal && fresh.CommitCheckpointRestore(*terminal, restore) &&
        fresh.View().phase == ExperimentPhase::Ended && !fresh.ActivateRecoveredCheckpoint(restore).accepted &&
        !fresh.CommitCheckpointRestore(*point, {source, 2, 8});
}
}
