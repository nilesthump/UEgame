#pragma once
#include "SettlementChecks.h"
#include <algorithm>

namespace experiment::checks {
inline bool DeliveryRecordHistory(ExperimentSession session, RevisitContentId first, RevisitContentId second,
    bool teacherFirst, FactContext start, FactContext finish) {
    using Mode = media::DeliveryMode;
    const auto run = start.runId;
    const DeliveryRecord a{Mode::TextFallback, 5, 2, 0};
    const DeliveryRecord b{teacherFirst ? Mode::TextOnlyChosen : Mode::VoiceAndText, 6, 4, 1};
    const auto earlier = teacherFirst ? &ExperimentRunState::teacherDelivery : &ExperimentRunState::crowdDelivery;
    const auto later = teacherFirst ? &ExperimentRunState::crowdDelivery : &ExperimentRunState::teacherDelivery;
    for (const DeliveryRecord invalid : {DeliveryRecord{static_cast<Mode>(99), 5, 2, 0},
        DeliveryRecord{a.mode, 0, 2, 0}, DeliveryRecord{a.mode, 5, 3, 0}, DeliveryRecord{a.mode, 5, 2, 1}})
        if (session.NotifyRevisitContentDelivered(start, first, 2, invalid).accepted) return false;
    if (!session.NotifyRevisitContentDelivered(start, first, 2, a).accepted ||
        session.NotifyRevisitContentDelivered(finish, first, 3, DeliveryRecord{b.mode, 5, 3, 0}).accepted) return false;
    const auto partial = session.CaptureCheckpoint({run, 0, 1});
    if (!partial || partial->state.*earlier != a || partial->state.*later) return false;
    const SessionRestoreKey restore{partial->source, 1, 1};
    auto changed = *partial;
    changed.state.*earlier = std::nullopt;
    if (!session.ValidateCheckpoint(changed, restore)) return false;
    changed.state.*later = a;
    if (session.ValidateCheckpoint(changed, restore)) return false;
    changed = *partial;
    for (const DeliveryRecord invalid : {DeliveryRecord{static_cast<Mode>(99), 5, 2, 0},
        DeliveryRecord{a.mode, 0, 2, 0}, DeliveryRecord{a.mode, 5, 0, 0},
        DeliveryRecord{a.mode, 5, 1, 0}, DeliveryRecord{a.mode, 5, 2, 1}}) {
        changed.state.*earlier = invalid;
        if (session.ValidateCheckpoint(changed, restore)) return false;
    }
    if (!session.CommitCheckpointRestore(*partial, restore) ||
        !session.ActivateRecoveredCheckpoint(restore).accepted) return false;
    finish.recoveryGeneration = 1;
    auto stale = b;
    stale.recoveryGeneration = 0;
    if (session.NotifyRevisitContentDelivered(finish, second, 4, stale).accepted) return false;
    const auto closed = session.NotifyRevisitContentDelivered(finish, second, 4, b);
    if (!closed.accepted || closed.commands.size() != 1 || !session.TryConsumeEffect(closed.commands[0])) return false;
    const auto terminal = session.CaptureCheckpoint({run, 1, 2});
    if (!terminal || terminal->state.*earlier != a || terminal->state.*later != b) return false;
    ExperimentSession reader(run);
    const SessionRestoreKey load{terminal->source, 2, 2};
    if (!reader.ValidateCheckpoint(*terminal, load)) return false;
    changed = *terminal;
    changed.state.*earlier = b;
    if (reader.ValidateCheckpoint(changed, load)) return false; // Duplicate playback.
    changed = *terminal;
    (changed.state.*earlier)->recoveryGeneration = 1;
    changed.state.*later = stale;
    if (reader.ValidateCheckpoint(changed, load)) return false; // Recovery order reversed.
    changed = *terminal;
    ++changed.lastPlaybackGeneration;
    if (reader.ValidateCheckpoint(changed, load)) return false;
    changed = *terminal;
    (changed.state.*earlier).reset();
    if (!reader.ValidateCheckpoint(changed, load)) return false; // One pre-upgrade receipt.
    (changed.state.*later).reset();
    return reader.ValidateCheckpoint(changed, load);
}

inline bool RevisitContentReceipts() {
    using Id = RevisitContentId;
    struct Branch { RescueMethod method; Id crowd; Id teacher; };
    constexpr Branch branches[] = {{RescueMethod::Sword, Id::CrowdSword, Id::TeacherSword},
        {RescueMethod::Magic, Id::CrowdMagic, Id::TeacherMagic},
        {RescueMethod::Mixed, Id::CrowdMixed, Id::TeacherMixed}};
    constexpr RunId run = 71;
    for (const auto& branch : branches) for (bool teacherFirst : {false, true}) {
        auto session = ReadySession(run, false);
        session.NotifyThreatDiscovered({{run, 1, {1, 1}}});
        if (branch.method != RescueMethod::Magic)
            session.NotifyActionUsed({{run, 2, {2, 2}}, 2, ActionKind::Sword});
        if (branch.method != RescueMethod::Sword)
            session.NotifyActionUsed({{run, 3, {3, 3}}, 3, ActionKind::Magic});
        auto first = branch.crowd;
        auto second = branch.teacher;
        if (teacherFirst) std::swap(first, second);
        const auto deliver = [&](Id id, std::uint64_t generation, const FactContext& context) {
            return session.NotifyRevisitContentDelivered(context, id, generation);
        };
        const FactContext firstContext{run, 10, {24, 34}};
        const FactContext secondContext{run, 11, {26, 36}};
        if (deliver(first, 1, firstContext).accepted) return false;
        const auto success = Settle(session, 4, 1, true, true, true);
        if (success.commands.size() != 2 || !session.TryConsumeEffect(success.commands[0]) ||
            !session.TryConsumeEffect(success.commands[1])) return false;
        const auto token = success.commands[1].requestId;
        session.NotifySkipReady({run, 5, {12, 22}}, token, SkipMilestone::EnvironmentSettled);
        session.NotifySkipReady({run, 6, {14, 24}}, token, SkipMilestone::TownPrepared);
        const auto restore = session.NotifySkipReady({run, 7, {16, 26}}, token, SkipMilestone::TransitionFinished);
        if (restore.commands.size() != 1 || !session.TryConsumeEffect(restore.commands[0]) ||
            deliver(first, 1, firstContext).accepted ||
            !session.NotifyControlRestored({run, 8, {20, 30}}, token)) return false;
        for (const auto& other : branches)
            if (other.method != branch.method &&
                (deliver(other.crowd, 1, firstContext).accepted || deliver(other.teacher, 1, firstContext).accepted))
                return false;
        if (deliver(static_cast<Id>(4), 1, firstContext).accepted || deliver(first, 0, firstContext).accepted ||
            deliver(first, 1, {run + 1, 10, {24, 34}}).accepted ||
            deliver(first, 1, {run, 8, {24, 34}}).accepted ||
            deliver(first, 1, {run, 10, {24, 29}}).accepted) return false;
        if (!DeliveryRecordHistory(session, first, second, teacherFirst, firstContext, secondContext)) return false;
        const auto progress = deliver(first, 2, firstContext);
        const auto view = session.View();
        if (!progress.accepted || !progress.commands.empty() || view.phase != ExperimentPhase::Revisit ||
            view.teacherRecallDelivered != teacherFirst || view.crowdContentDelivered == teacherFirst ||
            view.revisitCompletedAt || deliver(first, 3, secondContext).accepted ||
            deliver(second, 2, secondContext).accepted || deliver(second, 3, firstContext).accepted) return false;
        const auto finish = deliver(second, 3, secondContext);
        const auto result = session.View();
        if (!finish.accepted || finish.commands.size() != 1 || finish.commands[0].kind != EffectKind::StopRun ||
            !session.TryConsumeEffect(finish.commands[0]) || session.TryConsumeEffect(finish.commands[0]) ||
            result.phase != ExperimentPhase::Ended || !result.teacherRecallDelivered || !result.crowdContentDelivered ||
            !result.revisitCompletedAt || result.revisitCompletedAt->realSeconds != 36 ||
            deliver(second, 4, {run, 12, {27, 37}}).accepted) return false;
    }
    return true;
}
}
