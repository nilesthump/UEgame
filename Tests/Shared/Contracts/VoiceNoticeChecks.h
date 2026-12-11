#pragma once

#include "../../../Source/UEgame/Private/Contracts/VoiceNotice.h"
#include <limits>

namespace experiment::checks {

inline media::VoiceInstanceKey ExampleVoiceInstance() {
    return {{41, 2, 3, 14, 5, 6, 7, "CrowdSword", "NAR-0001", 1, 8}, 9, 4, 1};
}

inline bool VoiceNoticeIdentity() {
    std::optional<media::VoiceNoticeCursor> unbound{media::VoiceNoticeCursor{}};
    if (media::ConsumeVoiceNotice(unbound, {{}, 1, 0.0, media::VoiceNoticeKind::EndCandidate, {}})) {
        return false;
    }
    const auto key = ExampleVoiceInstance();
    std::optional<media::VoiceNoticeCursor> active{{key, 0}};
    media::VoiceNotice notice{key, 1, 2.5, media::VoiceNoticeKind::EndCandidate, {}};
    auto rejectsChangedKey = [&](auto change) {
        notice.instance = key;
        change(notice.instance);
        return !media::ConsumeVoiceNotice(active, notice) && active->lastConsumedSerial == 0;
    };
    return rejectsChangedKey([](auto& k) { ++k.playback.runId; }) &&
        rejectsChangedKey([](auto& k) { ++k.playback.environmentEpoch; }) &&
        rejectsChangedKey([](auto& k) { ++k.playback.recoveryGeneration; }) &&
        rejectsChangedKey([](auto& k) { ++k.playback.speakerEntity; }) &&
        rejectsChangedKey([](auto& k) { ++k.playback.speakerBindingRevision; }) &&
        rejectsChangedKey([](auto& k) { ++k.playback.pawnGeneration; }) &&
        rejectsChangedKey([](auto& k) { ++k.playback.viewportGeneration; }) &&
        rejectsChangedKey([](auto& k) { k.playback.contentId = "TeacherSword"; }) &&
        rejectsChangedKey([](auto& k) { k.playback.segmentId = "NAR-0005"; }) &&
        rejectsChangedKey([](auto& k) { ++k.playback.contentRevision; }) &&
        rejectsChangedKey([](auto& k) { ++k.playback.playbackGeneration; }) &&
        rejectsChangedKey([](auto& k) { ++k.audioInstanceGeneration; }) &&
        rejectsChangedKey([](auto& k) { ++k.audioRevision; }) &&
        rejectsChangedKey([](auto& k) { ++k.deviceBindingRevision; });
}

inline bool VoiceNoticeOrdering() {
    auto key = ExampleVoiceInstance();
    std::optional<media::VoiceNoticeCursor> active{{key, 0}};
    media::VoiceNotice notice{key, 0, 0.0, media::VoiceNoticeKind::PlayingObserved, {}};
    if (media::ConsumeVoiceNotice(active, notice)) return false;
    notice.serial = 2;
    if (!media::ConsumeVoiceNotice(active, notice) || media::ConsumeVoiceNotice(active, notice)) return false;
    notice.serial = 1;
    if (media::ConsumeVoiceNotice(active, notice)) return false;
    notice.serial = 3;
    notice.kind = media::VoiceNoticeKind::EndCandidate;
    for (double invalidTime : {-1.0, std::numeric_limits<double>::infinity(),
                               std::numeric_limits<double>::quiet_NaN()}) {
        notice.observedRealSeconds = invalidTime;
        if (media::ConsumeVoiceNotice(active, notice) || active->lastConsumedSerial != 2) return false;
    }
    notice.observedRealSeconds = 1.0;
    if (!media::ConsumeVoiceNotice(active, notice)) return false;
    active.reset();
    ++notice.serial;
    if (media::ConsumeVoiceNotice(active, notice)) return false;
    ++key.audioInstanceGeneration;
    active = media::VoiceNoticeCursor{key, 0};
    if (media::ConsumeVoiceNotice(active, notice)) return false;
    return media::ConsumeVoiceNotice(active, {key, 1, 2.0, media::VoiceNoticeKind::Fault, "Device lost"}) &&
        active->lastConsumedSerial == 1;
}

}
