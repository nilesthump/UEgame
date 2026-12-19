#pragma once

#include "experiment/Session/VoiceNotice.h"
#include <utility>

namespace experiment::media {

enum class DeliveryMode { VoiceAndText, TextOnlyChosen, TextFallback };
enum class PresentationOutcome { Pending, Complete, Interrupted, AudioFault, ContentFault };

// B10 locks the content and policy when Narrative admits a job. A null key
// content classification denotes an optional segment; it never produces a Session fact.
struct MediaJob {
    RevisitPlaybackKey key;
    std::optional<RevisitContentId> keyContent;
    DeliveryMode mode{};
    std::uint64_t policyRevision{};
    double minimumReadSeconds{};
    std::optional<VoiceInstanceKey> voice;
    double minimumVoiceSeconds{}; // From the validated asset window for this binding.
};

// Presentation samples after applying loss of focus, cancellation and freeze.
// Both producers use the same active media clock, excluding frozen wall time.
// ContinuousFrom resets on interrupted drawing, viewport changes and save pauses.
struct SubtitleEvidence {
    RevisitPlaybackKey key;
    std::uint64_t sampleSerial{};
    double continuousFrom{};
    double sampledAt{};
    bool fullTextReadable{};
    std::uint64_t readInterval{};
};

// On a normal save only, B10 verifies the freeze token, all bindings and the
// paused instance before resuming. The covered prefix can qualify voice
// coverage; it never counts toward the new continuous subtitle duration.
struct ResumedVoiceCoverage {
    VoiceInstanceKey instance;
    std::uint64_t readInterval{};
    double coveredFrom{}, coveredUntil{};
};
// PlayingObserved and EndCandidate must belong to the same B11 binding.
struct VoiceEvidence {
    VoiceInstanceKey instance;
    std::optional<double> firstPlayingAt;
    std::optional<double> endedAt;
    bool fault{}; // Includes invalidation, startup timeout and playback timeout.
    std::optional<ResumedVoiceCoverage> beforeSave{};
};

struct PresentationReceipt {
    RevisitPlaybackKey key;
    DeliveryMode mode{};
    std::uint64_t policyRevision{};
    std::uint64_t sampleSerial{};
    double sampledAt{};
    PresentationOutcome outcome{};
    bool operator==(const PresentationReceipt&) const = default;
};

[[nodiscard]] inline PresentationReceipt EvaluatePresentation(
    const MediaJob& job, const SubtitleEvidence& text, const std::optional<VoiceEvidence>& voice) {
    const auto receipt = [&](PresentationOutcome outcome) {
        return PresentationReceipt{job.key, job.mode, job.policyRevision, text.sampleSerial,
                                   text.sampledAt, outcome};
    };
    if (text.key != job.key || !text.fullTextReadable) return receipt(PresentationOutcome::Interrupted);
    if (!job.key.runId || !job.key.playbackGeneration || job.key.contentId.empty() ||
        job.key.segmentId.empty() || !job.key.contentRevision || !job.policyRevision || !text.sampleSerial ||
        !std::isfinite(text.continuousFrom) || text.continuousFrom < 0.0 ||
        !std::isfinite(text.sampledAt) || text.sampledAt < text.continuousFrom ||
        !std::isfinite(job.minimumReadSeconds) || job.minimumReadSeconds <= 0.0) {
        return receipt(PresentationOutcome::ContentFault);
    }
    switch (job.mode) {
    case DeliveryMode::VoiceAndText: {
        if (!job.voice || job.voice->playback != job.key ||
            !job.voice->audioInstanceGeneration || !job.voice->audioRevision ||
            !std::isfinite(job.minimumVoiceSeconds) || job.minimumVoiceSeconds <= 0.0) {
            return receipt(PresentationOutcome::AudioFault);
        }
        if (!voice || voice->instance != *job.voice) return receipt(PresentationOutcome::Pending);
        if (voice->fault) return receipt(PresentationOutcome::AudioFault);
        if (!voice->endedAt) return receipt(PresentationOutcome::Pending);
        if (!voice->firstPlayingAt || !std::isfinite(*voice->firstPlayingAt) ||
            *voice->firstPlayingAt < 0.0 || !std::isfinite(*voice->endedAt) ||
            *voice->endedAt > text.sampledAt ||
            *voice->endedAt - *voice->firstPlayingAt < job.minimumVoiceSeconds) {
            return receipt(PresentationOutcome::AudioFault);
        }
        if (text.continuousFrom > *voice->firstPlayingAt) {
            const auto& prefix = voice->beforeSave;
            if (!prefix || prefix->instance != voice->instance || !text.readInterval ||
                prefix->readInterval != text.readInterval || !std::isfinite(prefix->coveredFrom) ||
                !std::isfinite(prefix->coveredUntil) || prefix->coveredFrom < 0.0 ||
                prefix->coveredFrom > *voice->firstPlayingAt || prefix->coveredUntil > text.sampledAt ||
                (prefix->coveredUntil < text.continuousFrom && prefix->coveredUntil < *voice->endedAt))
                return receipt(PresentationOutcome::Interrupted);
        }
        break;
    }
    case DeliveryMode::TextOnlyChosen:
    case DeliveryMode::TextFallback:
        if (job.voice) return receipt(PresentationOutcome::ContentFault);
        break;
    default:
        return receipt(PresentationOutcome::ContentFault);
    }
    return receipt(text.sampledAt - text.continuousFrom >= job.minimumReadSeconds
        ? PresentationOutcome::Complete : PresentationOutcome::Pending);
}

// Narrative owns the live job. Cancel clears it before stopping the old
// component. A Completed value is returned only after the single channel is sealed.
[[nodiscard]] inline std::optional<MediaJob> SealPresentedJob(
    std::optional<MediaJob>& active, const PresentationReceipt& receipt, bool admissionOpen,
    const SubtitleEvidence& latest, const std::optional<VoiceEvidence>& liveVoice) {
    if (!admissionOpen || !active || receipt.outcome != PresentationOutcome::Complete ||
        EvaluatePresentation(*active, latest, liveVoice) != receipt)
        return std::nullopt;
    auto completed = std::move(active);
    active.reset();
    return completed;
}

// Narrative chooses a fresh generation after a voice fault or a project mute
// change. The replacement carries the same classification but no old voice or subtitle evidence.
[[nodiscard]] inline std::optional<MediaJob> StartTextReplacement(
    const MediaJob& previous, DeliveryMode mode, std::uint64_t generation) {
    if (generation <= previous.key.playbackGeneration || previous.mode != DeliveryMode::VoiceAndText ||
        (mode != DeliveryMode::TextOnlyChosen && mode != DeliveryMode::TextFallback)) return std::nullopt;
    RevisitPlaybackKey nextKey = previous.key;
    nextKey.playbackGeneration = generation;
    return MediaJob{std::move(nextKey), previous.keyContent, mode, previous.policyRevision,
                    previous.minimumReadSeconds, std::nullopt, 0.0};
}

}
