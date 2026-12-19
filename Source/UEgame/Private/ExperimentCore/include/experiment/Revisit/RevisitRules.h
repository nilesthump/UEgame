#pragma once

#include "experiment/Session/MediaPresentation.h"
#include <string_view>

namespace experiment {

enum class RevisitSlot { Crowd, Teacher, Nudge };
struct RevisitContentDescriptor {
    RescueMethod branch{};
    RevisitSlot slot{};
    std::string_view scene, segment;
    std::optional<RevisitContentId> keyContent;
};

struct RevisitRanges {
    double teacherEnter{}, teacherExit{}, nudgeExit{};
    double crowdEnter{}, crowdExit{}, retrySeconds{};
    bool requireSightWhileSpeaking{};
};

struct RevisitSpeaker {
    std::uint64_t entity{}, revision{};
    double meters{};
};

// SubtitleEvidence::sampledAt, VoiceEvidence and RevisitSample::now are on the
// same monotonic media clock (seconds, excluding verified checkpoint pauses).
// The host also checks the actual viewport and that at most one frame elapsed.
inline constexpr double RevisitMaximumPaintAge = 0.25;

// All measurements must come from one authoritative, ordered gameplay sample.
struct RevisitSample {
    RunId run{};
    std::uint64_t epoch{}, recovery{}, pawn{}, viewport{};
    RescueMethod branch{};
    bool inRevisit{}, controlsBound{}, unobscured{}, teacherVisible{};
    bool heardCrowd{}, heardTeacher{}, voiceMuted{};
    RevisitSpeaker teacher, crowd;
    double now{};
};

struct RevisitInteractionCursor {
    std::uint64_t approachGeneration{};
    bool metTeacher{}, nearCrowd{};
    double retryAt{};
};
struct RevisitOpportunity {
    RevisitInteractionCursor next;
    bool nudge{};
};
struct RevisitSegment {
    RevisitSlot slot{};
    std::uint64_t revision{};
    media::MediaJob media;
};
enum class RevisitDecision {
    Wait, Interrupt, RestartAsTextFallback, RestartAsTextOnly, RestartWithVoice, Complete, ContentFault
};

// Paint serials count fresh, complete frames from the same viewport and layout.
// Clock values exclude frozen capture time. A missing sample breaks continuity.
struct RevisitReadWindow {
    std::uint64_t serial{}, layout{}, interval{};
    double began{}, last{};
};
struct RevisitPaint {
    std::uint64_t serial{}, layout{};
    double at{};
    bool readable{};
};

struct RevisitRules final {
    static std::optional<RevisitContentDescriptor> Describe(RescueMethod branch, RevisitSlot slot) noexcept;
    static bool ValidRanges(const RevisitRanges&) noexcept;
    static RevisitOpportunity EvaluateNudge(const RevisitSample&, const RevisitRanges&,
        const RevisitInteractionCursor&, bool channelFree) noexcept;
    static std::optional<RevisitSlot> SelectNext(const RevisitSample&, const RevisitRanges&,
        const RevisitOpportunity&, std::optional<RevisitSlot> current) noexcept;
    static bool EvaluateInterruption(const RevisitSample&, const RevisitRanges&,
        const RevisitSegment&) noexcept;
    static std::optional<RevisitReadWindow> AdvanceRead(const RevisitReadWindow&,
        const RevisitPaint&, double maximumGap) noexcept;
    static RevisitDecision EvaluateDelivery(const RevisitSample&, const RevisitRanges&,
        const RevisitSegment&, std::uint64_t policyRevision,
        const media::PresentationReceipt&, const media::SubtitleEvidence&,
        const std::optional<media::VoiceEvidence>&);
};
}
