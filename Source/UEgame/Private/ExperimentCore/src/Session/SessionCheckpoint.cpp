#include "experiment/Session/ExperimentSession.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace experiment {
namespace {
bool IsMoment(ExperimentMoment value) {
    return std::isfinite(value.engineWorldSeconds) && std::isfinite(value.realSeconds) &&
           value.engineWorldSeconds >= 0 && value.realSeconds >= 0;
}
bool AtOrAfter(ExperimentMoment a, ExperimentMoment b) {
    return a.engineWorldSeconds >= b.engineWorldSeconds && a.realSeconds >= b.realSeconds;
}
bool ValidDeliveries(const ExperimentSessionCheckpoint& point) {
    const auto& s = point.state;
    const auto& crowd = s.crowdDelivery;
    const auto& teacher = s.teacherDelivery;
    const bool both = s.crowdContentDelivered && s.teacherRecallDelivered;
    const auto matches = [&](const std::optional<DeliveryRecord>& record, bool delivered) {
        if (!record) return true; // Legacy deliveries have no policy or mode to reconstruct.
        return delivered && record->IsValid() && record->recoveryGeneration <= point.source.generation &&
            (!s.discovery || record->recoveryGeneration >= s.discovery->recoveryGeneration) &&
            (!s.firstAttack || record->recoveryGeneration >= s.firstAttack->recoveryGeneration) &&
            (both ? record->playbackGeneration <= point.lastPlaybackGeneration :
                    record->playbackGeneration == point.lastPlaybackGeneration);
    };
    if (!matches(crowd, s.crowdContentDelivered) || !matches(teacher, s.teacherRecallDelivered)) return false;
    if (!crowd || !teacher) return true;
    // Either speaker may be first. Restores advance the recovery generation
    // without changing the first speaker's already sealed record.
    const auto& earlier = crowd->playbackGeneration < teacher->playbackGeneration ? *crowd : *teacher;
    const auto& later = crowd->playbackGeneration < teacher->playbackGeneration ? *teacher : *crowd;
    return earlier.playbackGeneration < later.playbackGeneration &&
        later.playbackGeneration == point.lastPlaybackGeneration &&
        earlier.recoveryGeneration <= later.recoveryGeneration;
}
bool ValidPhaseState(const ExperimentSessionCheckpoint& point) {
    const auto& s = point.state;
    const bool bothDelivered = s.crowdContentDelivered && s.teacherRecallDelivered;
    if (!ValidDeliveries(point) || bool(s.revisitCompletedAt) != bothDelivered ||
        ((s.teacherRecallDelivered || s.crowdContentDelivered) != (point.lastPlaybackGeneration != 0)) ||
        ((s.teacherRecallDelivered || s.crowdContentDelivered) && !s.revisitStartedAt)) return false;
    if (s.worldStartedAt && !IsMoment(*s.worldStartedAt)) return false;
    if (s.rescueResult) {
        const auto& result = *s.rescueResult;
        if (!s.worldStartedAt || !IsMoment(result.closedAt) || !AtOrAfter(result.closedAt, *s.worldStartedAt) ||
            result.succeeded != bool(result.method) || result.succeeded == (result.childDied || result.playerDied) ||
            bool(result.elapsedRealSeconds) != bool(s.firstAttack) ||
            (result.elapsedRealSeconds && (!std::isfinite(*result.elapsedRealSeconds) ||
             *result.elapsedRealSeconds != result.closedAt.realSeconds - s.firstAttack->occurredAt.realSeconds))) return false;
        if (result.succeeded) {
            if (!s.swordUsed && !s.magicUsed) return false;
            auto method = s.swordUsed ? (s.magicUsed ? RescueMethod::Mixed : RescueMethod::Sword) : RescueMethod::Magic;
            if (result.method != method) return false;
        }
    }
    if (s.revisitStartedAt && (!s.rescueResult || !s.rescueResult->succeeded || !IsMoment(*s.revisitStartedAt) ||
        !AtOrAfter(*s.revisitStartedAt, s.rescueResult->closedAt) || !point.latestFactMoment ||
        !AtOrAfter(*point.latestFactMoment, *s.revisitStartedAt))) return false;
    if (s.revisitCompletedAt && (!IsMoment(*s.revisitCompletedAt) ||
        !AtOrAfter(*s.revisitCompletedAt, *s.revisitStartedAt))) return false;
    switch (s.phase) {
    case ExperimentPhase::Preparing:
        return !s.worldStartedAt && !s.rescueResult && !s.discovery && !s.firstAttack && !s.revisitStartedAt &&
               !s.aftermathObserved && !s.swordUsed && !s.magicUsed && point.latestFactSequence == 0;
    case ExperimentPhase::Rescue: return s.worldStartedAt && !s.rescueResult && !s.revisitStartedAt;
    case ExperimentPhase::TimeSkip: return s.rescueResult && s.rescueResult->succeeded && !s.revisitStartedAt;
    case ExperimentPhase::Revisit: return s.revisitStartedAt && !bothDelivered && point.latestFactMoment;
    case ExperimentPhase::Ended: return s.rescueResult && (s.rescueResult->succeeded ? bothDelivered : !s.revisitStartedAt);
    }
    return false;
}
bool ValidHistory(const ExperimentSessionCheckpoint& point) {
    const auto& s = point.state;
    const auto validFact = [&](const FactContext& fact) {
        return fact.runId == s.runId && fact.recoveryGeneration <= point.source.generation && fact.sequence &&
            fact.sequence <= point.latestFactSequence && s.worldStartedAt && IsMoment(fact.occurredAt) &&
            AtOrAfter(fact.occurredAt, *s.worldStartedAt) &&
            (!point.latestFactMoment || AtOrAfter(*point.latestFactMoment, fact.occurredAt)) &&
            (!s.rescueResult || AtOrAfter(s.rescueResult->closedAt, fact.occurredAt)) &&
            (s.phase != ExperimentPhase::Rescue || point.acceptedSequences.contains(fact.sequence));
    };
    if ((s.discovery && !validFact(*s.discovery)) || (s.firstAttack && !validFact(*s.firstAttack)) ||
        (point.latestFactMoment && (!s.worldStartedAt || !IsMoment(*point.latestFactMoment) ||
         !AtOrAfter(*point.latestFactMoment, *s.worldStartedAt)))) return false;
    if (s.phase != ExperimentPhase::Rescue)
        return point.acceptedSequences.empty() && point.usedActions.empty() && point.directedActions.empty() &&
            !point.lastSettledBatch;
    if (point.directedActions.contains(0) || point.directedActions.empty() == bool(s.firstAttack) ||
        bool(point.latestFactMoment) != !point.acceptedSequences.empty()) return false;
    std::uint64_t maxSequence = 0;
    for (auto sequence : point.acceptedSequences) {
        if (!sequence) return false;
        maxSequence = std::max(maxSequence, sequence);
    }
    std::unordered_set<ActionId> actions;
    std::unordered_set<std::uint64_t> uses;
    bool sword = false, magic = false;
    for (const auto& used : point.usedActions) {
        if (!validFact(used.context) || !used.actionId || !actions.insert(used.actionId).second ||
            !uses.insert(used.context.sequence).second ||
            (used.kind != ActionKind::Sword && used.kind != ActionKind::Magic)) return false;
        if (!s.discovery || used.context.sequence <= s.discovery->sequence) continue;
        sword |= used.kind == ActionKind::Sword;
        magic |= used.kind == ActionKind::Magic;
    }
    return maxSequence == point.latestFactSequence && sword == s.swordUsed && magic == s.magicUsed;
}
}

bool ExperimentSession::EndForTechnicalFault(ExperimentMoment at) {
    if (!state_.runId || state_.phase == ExperimentPhase::Ended || !IsMoment(at)) return false;
    for (const auto& previous : {state_.worldStartedAt, latestFactMoment_, state_.revisitStartedAt})
        if (previous && !AtOrAfter(at, *previous)) return false;
    if (state_.rescueResult && !AtOrAfter(at, state_.rescueResult->closedAt)) return false;
    InvalidatePendingEffects();
    awaitingActivation_.reset();
    state_.technicallyEndedAt = at;
    state_.phase = ExperimentPhase::Ended;
    return true;
}

std::optional<ExperimentSessionCheckpoint> ExperimentSession::CaptureCheckpoint(SessionCaptureKey key) const {
    if (!key.run || key.run != state_.runId || key.generation != recoveryGeneration_ ||
        !key.capture || !pendingEffects_.empty()) return std::nullopt;
    return ExperimentSessionCheckpoint{key, state_, acceptedSequences_, directedActions_, usedActions_,
        lastSettledBatch_, latestFactSequence_, latestFactMoment_, lastPlaybackGeneration_, nextRequestId_};
}

bool ExperimentSession::ValidateCheckpoint(const ExperimentSessionCheckpoint& value, SessionRestoreKey key) const {
    return state_.phase != ExperimentPhase::Ended && ValidateRestoreSource(value, key);
}

bool ExperimentSession::ValidateUnpublishedTerminalRecovery(const ExperimentSessionCheckpoint& value, SessionRestoreKey key) const {
    return state_.phase == ExperimentPhase::Ended && value.state.phase != ExperimentPhase::Ended &&
        ValidateRestoreSource(value, key);
}

bool ExperimentSession::ValidateRestoreSource(const ExperimentSessionCheckpoint& value, SessionRestoreKey key) const {
    if (!key.operation || !key.source.run || !key.source.capture || key.source != value.source ||
        key.source.run != state_.runId || value.state.runId != state_.runId ||
        key.generation <= recoveryGeneration_ || key.generation <= key.source.generation ||
        value.nextRequestId == 0 || value.nextRequestId == std::numeric_limits<std::uint64_t>::max()) return false;
    if (!value.state.technicallyEndedAt) return ValidPhaseState(value) && ValidHistory(value);
    const auto& state = value.state;
    const auto end = *state.technicallyEndedAt;
    if (state.phase != ExperimentPhase::Ended || !IsMoment(end) || state.revisitCompletedAt ||
        (state.rescueResult && (!state.rescueResult->succeeded || !AtOrAfter(end, state.rescueResult->closedAt)))) return false;
    for (const auto& previous : {state.worldStartedAt, value.latestFactMoment, state.revisitStartedAt})
        if (previous && !AtOrAfter(end, *previous)) return false;
    // Preserve and validate the exact history at the last playable phase.
    auto before = value;
    before.state.technicallyEndedAt.reset();
    before.state.phase = state.revisitStartedAt ? ExperimentPhase::Revisit :
        state.rescueResult ? ExperimentPhase::TimeSkip :
        state.worldStartedAt ? ExperimentPhase::Rescue : ExperimentPhase::Preparing;
    return ValidPhaseState(before) && ValidHistory(before);
}

bool ExperimentSession::CommitCheckpointRestore(const ExperimentSessionCheckpoint& value, SessionRestoreKey key) {
    if (!ValidateCheckpoint(value, key)) return false;
    InstallCheckpoint(value, key);
    return true;
}

bool ExperimentSession::CommitUnpublishedTerminalRecovery(const ExperimentSessionCheckpoint& value, SessionRestoreKey key) {
    if (!ValidateUnpublishedTerminalRecovery(value, key)) return false;
    InstallCheckpoint(value, key);
    return true;
}

void ExperimentSession::InstallCheckpoint(const ExperimentSessionCheckpoint& value, SessionRestoreKey key) {
    InvalidatePendingEffects();
    state_ = value.state;
    acceptedSequences_ = value.acceptedSequences;
    directedActions_ = value.directedActions;
    usedActions_ = value.usedActions;
    lastSettledBatch_ = value.lastSettledBatch;
    latestFactSequence_ = value.latestFactSequence;
    latestFactMoment_ = value.latestFactMoment;
    lastPlaybackGeneration_ = value.lastPlaybackGeneration;
    nextRequestId_ = value.nextRequestId;
    recoveryGeneration_ = key.generation;
    awaitingActivation_ = key;
}

ExperimentStepEffects ExperimentSession::ActivateRecoveredCheckpoint(SessionRestoreKey committedAndReady) {
    if (!awaitingActivation_ || *awaitingActivation_ != committedAndReady ||
        state_.phase == ExperimentPhase::Ended) return {};
    awaitingActivation_.reset();
    ExperimentStepEffects result{true, RescueDecision::Continue, {}};
    if (state_.phase == ExperimentPhase::TimeSkip) result.commands.push_back(IssueEffect(EffectKind::ResumeTimeSkip));
    return result;
}
}
