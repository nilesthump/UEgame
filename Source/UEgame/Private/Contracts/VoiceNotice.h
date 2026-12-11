#pragma once

#include "experiment/Session/ExperimentSession.h"
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace experiment::media {

struct RevisitPlaybackKey {
    RunId runId{};
    std::uint64_t environmentEpoch{};
    std::uint64_t recoveryGeneration{};
    std::uint64_t speakerEntity{};
    std::uint64_t speakerBindingRevision{};
    // Together with runId, identifies the local player's bound pawn.
    std::uint64_t pawnGeneration{};
    std::uint64_t viewportGeneration{};
    std::string contentId;
    std::string segmentId;
    std::uint64_t contentRevision{};
    std::uint64_t playbackGeneration{};
    bool operator==(const RevisitPlaybackKey&) const = default;
};

struct VoiceInstanceKey {
    RevisitPlaybackKey playback;
    std::uint64_t audioInstanceGeneration{};
    std::uint64_t audioRevision{};
    std::uint64_t deviceBindingRevision{};
    bool operator==(const VoiceInstanceKey&) const = default;
};

// B11 VoiceComponent enqueues notices in serial order with the key captured
// when the component was created, including when Stop triggers Finished.
enum class VoiceNoticeKind { PlayingObserved, EndCandidate, Fault };
struct VoiceNotice {
    VoiceInstanceKey instance;
    std::uint64_t serial{};
    double observedRealSeconds{};
    VoiceNoticeKind kind{VoiceNoticeKind::Fault};
    std::string reason;
};

// B10 Presentation owns one cursor for the currently admitting instance.
// Revoke it before stopping the voice. A replacement starts at serial zero.
struct VoiceNoticeCursor {
    VoiceInstanceKey instance;
    std::uint64_t lastConsumedSerial{};
};

// Only the ordered presentation step drains live notices. It applies pending
// cancellations first and holds notices arriving behind the freeze barrier.
// An end candidate still needs subtitle evidence and narrative aggregation.
[[nodiscard]] inline bool ConsumeVoiceNotice(std::optional<VoiceNoticeCursor>& active,
                                             const VoiceNotice& notice) noexcept {
    const auto& playback = notice.instance.playback;
    if (!active || active->instance != notice.instance || playback.runId == 0 ||
        playback.playbackGeneration == 0 || playback.contentId.empty() || playback.segmentId.empty() ||
        notice.instance.audioInstanceGeneration == 0 ||
        notice.serial <= active->lastConsumedSerial ||
        !std::isfinite(notice.observedRealSeconds) || notice.observedRealSeconds < 0.0) {
        return false;
    }
    active->lastConsumedSerial = notice.serial;
    return true;
}

}
