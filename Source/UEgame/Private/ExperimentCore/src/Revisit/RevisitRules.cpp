#include "experiment/Revisit/RevisitRules.h"
#include <cmath>
#include <limits>

namespace experiment {
namespace {
using Slot = RevisitSlot;
using Method = RescueMethod;
using Id = RevisitContentId;
constexpr RevisitContentDescriptor Lines[]{
    {Method::Sword, Slot::Crowd, "revisit.crowd.sword", "NAR-0001", Id::CrowdSword},
    {Method::Magic, Slot::Crowd, "revisit.crowd.magic", "NAR-0002", Id::CrowdMagic},
    {Method::Mixed, Slot::Crowd, "revisit.crowd.mixed", "NAR-0007", Id::CrowdMixed},
    {Method::Sword, Slot::Teacher, "revisit.teacher.sword", "NAR-0005", Id::TeacherSword},
    {Method::Magic, Slot::Teacher, "revisit.teacher.magic", "NAR-0006", Id::TeacherMagic},
    {Method::Mixed, Slot::Teacher, "revisit.teacher.mixed", "NAR-0003", Id::TeacherMixed}
};

bool Nonnegative(double value) noexcept { return std::isfinite(value) && value >= 0.; }

bool Eligible(const RevisitSample& s, const RevisitRanges& ranges) noexcept {
    return s.inRevisit && s.controlsBound && s.unobscured && s.run && s.epoch && s.pawn &&
        s.viewport && Nonnegative(s.now) && s.teacher.entity && s.teacher.revision &&
        s.crowd.entity && s.crowd.revision && s.teacher.entity != s.crowd.entity &&
        Nonnegative(s.teacher.meters) && Nonnegative(s.crowd.meters) &&
        RevisitRules::ValidRanges(ranges) && RevisitRules::Describe(s.branch, Slot::Teacher).has_value();
}
}

std::optional<RevisitContentDescriptor> RevisitRules::Describe(Method branch, Slot slot) noexcept {
    for (const auto& line : Lines) {
        if (line.branch != branch) continue;
        if (slot == Slot::Nudge)
            return RevisitContentDescriptor{branch, slot, "revisit.teacher.nudge", "NAR-0008", std::nullopt};
        if (line.slot == slot) return line;
    }
    return std::nullopt;
}

bool RevisitRules::ValidRanges(const RevisitRanges& p) noexcept {
    return p.teacherEnter > 0. && p.teacherEnter < p.teacherExit && p.teacherExit < p.nudgeExit &&
        std::isfinite(p.nudgeExit) && p.crowdEnter > 0. && p.crowdEnter < p.crowdExit &&
        std::isfinite(p.crowdExit) && p.retrySeconds > 0. && std::isfinite(p.retrySeconds);
}

RevisitOpportunity RevisitRules::EvaluateNudge(const RevisitSample& s, const RevisitRanges& p,
    const RevisitInteractionCursor& previous, bool channelFree) noexcept {
    RevisitOpportunity plan{previous, false};
    auto& next = plan.next;
    if (!Eligible(s,p) || !Nonnegative(previous.retryAt)) {
        // A focus/map cancellation must not turn into a spatial exit on resume.
        next.metTeacher = next.nearCrowd = false;
        return plan;
    }
    next.nearCrowd = !s.heardCrowd && s.crowd.meters <= (previous.nearCrowd ? p.crowdExit : p.crowdEnter);
    if (s.heardTeacher) {
        next.metTeacher = false;
    } else if (previous.metTeacher && s.teacher.meters > p.teacherExit) {
        next.metTeacher = false;
        // Never defer a missed call until the channel becomes available.
        if (channelFree && !next.nearCrowd && previous.approachGeneration &&
            s.teacher.meters <= p.nudgeExit && s.now >= previous.retryAt && std::isfinite(s.now+p.retrySeconds)) {
            next.retryAt = s.now + p.retrySeconds;
            plan.nudge = true;
        }
    } else if (!previous.metTeacher && s.teacherVisible && s.teacher.meters <= p.teacherEnter &&
               previous.approachGeneration < std::numeric_limits<std::uint64_t>::max()) {
        ++next.approachGeneration;
        next.metTeacher = true;
    }
    return plan;
}

std::optional<RevisitSlot> RevisitRules::SelectNext(const RevisitSample& s, const RevisitRanges& p,
    const RevisitOpportunity& plan, std::optional<RevisitSlot> current) noexcept {
    if (!Eligible(s,p) || (current && *current != Slot::Nudge)) return {};
    if (!s.heardTeacher && plan.next.metTeacher && s.teacherVisible && s.teacher.meters <= p.teacherExit)
        return Slot::Teacher;
    if (!s.heardCrowd && plan.next.nearCrowd && s.crowd.meters <= p.crowdExit) return Slot::Crowd;
    if (!current && plan.nudge && !s.heardTeacher && s.teacher.meters > p.teacherExit &&
        s.teacher.meters <= p.nudgeExit) return Slot::Nudge;
    return {};
}

bool RevisitRules::EvaluateInterruption(const RevisitSample& s, const RevisitRanges& p,
    const RevisitSegment& job) noexcept {
    if (!Eligible(s,p)) return true;
    const auto line = Describe(s.branch,job.slot);
    const auto& k = job.media.key;
    const auto& speaker = job.slot == Slot::Crowd ? s.crowd : s.teacher;
    if (!line || line->scene != k.contentId || line->segment != k.segmentId ||
        line->keyContent != job.media.keyContent || !job.revision || job.revision != k.contentRevision ||
        k.runId != s.run || k.environmentEpoch != s.epoch || k.recoveryGeneration != s.recovery ||
        k.speakerEntity != speaker.entity || k.speakerBindingRevision != speaker.revision ||
        k.pawnGeneration != s.pawn || k.viewportGeneration != s.viewport || !k.playbackGeneration) return true;
    if (job.slot == Slot::Crowd) return s.heardCrowd || speaker.meters > p.crowdExit;
    if (job.slot == Slot::Nudge) return s.heardTeacher || speaker.meters > p.nudgeExit;
    return s.heardTeacher || speaker.meters > p.teacherExit || (p.requireSightWhileSpeaking && !s.teacherVisible);
}

std::optional<RevisitReadWindow> RevisitRules::AdvanceRead(const RevisitReadWindow& prior,
    const RevisitPaint& draw, double maximumGap) noexcept {
    if (!draw.layout || !draw.serial || !draw.readable || !Nonnegative(draw.at) ||
        !std::isfinite(maximumGap) || maximumGap <= 0. || draw.serial <= prior.serial ||
        !Nonnegative(prior.last) || draw.at < prior.last || !Nonnegative(prior.began) ||
        prior.began > prior.last || (prior.serial && (!prior.interval || !prior.layout))) return {};
    const bool continuous = prior.serial && prior.layout == draw.layout &&
        draw.serial == prior.serial+1 && draw.at-prior.last <= maximumGap;
    if (!continuous && prior.interval == std::numeric_limits<std::uint64_t>::max()) return {};
    return RevisitReadWindow{draw.serial, draw.layout, continuous ? prior.interval : prior.interval+1,
                             continuous ? prior.began : draw.at, draw.at};
}

RevisitDecision RevisitRules::EvaluateDelivery(const RevisitSample& s, const RevisitRanges& p,
    const RevisitSegment& job, std::uint64_t policy, const media::PresentationReceipt& receipt,
    const media::SubtitleEvidence& text, const std::optional<media::VoiceEvidence>& voice) {
    using D = RevisitDecision;
    using Mode = media::DeliveryMode;
    if (EvaluateInterruption(s,p,job) || job.media.policyRevision != policy || !policy) return D::Interrupt;
    if (s.voiceMuted && job.media.mode == Mode::VoiceAndText) return D::RestartAsTextOnly;
    if (!s.voiceMuted && job.media.mode == Mode::TextOnlyChosen) return D::RestartWithVoice;
    // A stale completion cannot close or interrupt the new job.
    if (receipt.key != job.media.key || receipt.mode != job.media.mode ||
        receipt.policyRevision != policy || receipt.sampleSerial != text.sampleSerial ||
        receipt.sampledAt != text.sampledAt || text.key != job.media.key) return D::Wait;
    if (!Nonnegative(text.sampledAt) || text.sampledAt > s.now ||
        s.now-text.sampledAt > RevisitMaximumPaintAge) return D::Interrupt;
    const auto observed = media::EvaluatePresentation(job.media,text,voice);
    if (observed != receipt) return D::Wait;
    switch (observed.outcome) {
    case media::PresentationOutcome::Complete: return D::Complete;
    case media::PresentationOutcome::Interrupted: return D::Interrupt;
    case media::PresentationOutcome::AudioFault: return D::RestartAsTextFallback;
    case media::PresentationOutcome::ContentFault: return D::ContentFault;
    case media::PresentationOutcome::Pending: return D::Wait;
    }
    return D::ContentFault;
}
}
