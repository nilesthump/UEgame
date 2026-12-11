#pragma once

#include "VoiceNoticeChecks.h"
#include "../../../Source/UEgame/Private/Contracts/MediaPresentation.h"

namespace experiment::checks {
inline bool MediaPresentationChecks() {
    using namespace media;
    using Outcome = PresentationOutcome;
    const auto instance = ExampleVoiceInstance();
    MediaJob job{instance.playback, RevisitContentId::CrowdSword, DeliveryMode::VoiceAndText, 3, 2.0, instance, 1.0};
    SubtitleEvidence text{job.key, 8, 2.0, 5.0, true};
    VoiceEvidence sound{instance, 2.5, 4.0, false};
    const auto hasOutcome = [&](Outcome expected) { return EvaluatePresentation(job, text, sound).outcome == expected; };
    if (!hasOutcome(Outcome::Complete)) return false;
    sound.endedAt.reset();
    if (!hasOutcome(Outcome::Pending)) return false;
    sound.endedAt = 3.0;
    if (!hasOutcome(Outcome::AudioFault)) return false;
    sound.endedAt = 4.0;
    text.continuousFrom = 3.0;
    if (!hasOutcome(Outcome::Interrupted)) return false;
    text.readInterval = 2;
    sound.beforeSave = ResumedVoiceCoverage{instance, 2, 2.5, 3.0};
    text.sampledAt = 4.0;
    if (!hasOutcome(Outcome::Pending)) return false;
    text.sampledAt = 5.0;
    if (!hasOutcome(Outcome::Complete)) return false;
    ++text.readInterval;
    if (!hasOutcome(Outcome::Interrupted)) return false;
    sound.beforeSave.reset();
    text.continuousFrom = 2.0;
    ++sound.instance.audioRevision;
    if (!hasOutcome(Outcome::Pending)) return false;
    sound.instance = instance;
    sound.fault = true;
    if (!hasOutcome(Outcome::AudioFault)) return false;
    for (auto mode : {DeliveryMode::TextOnlyChosen, DeliveryMode::TextFallback}) {
        auto next = StartTextReplacement(job, mode, job.key.playbackGeneration + 1);
        if (!next || next->keyContent != job.keyContent || next->voice ||
            StartTextReplacement(*next, DeliveryMode::TextFallback, next->key.playbackGeneration + 1) ||
            SealPresentedJob(next, EvaluatePresentation(job, text, VoiceEvidence{instance, 2.5, 4.0, false}), true, text, {})) return false;
        if (EvaluatePresentation(*next, text, {}).outcome != Outcome::Interrupted) return false;
        SubtitleEvidence fresh{next->key, 1, 6.0, 6.0, true};
        if (EvaluatePresentation(*next, fresh, {}).outcome != Outcome::Pending) return false;
        fresh.sampledAt += 3.0;
        fresh.fullTextReadable = false;
        if (EvaluatePresentation(*next, fresh, {}).outcome != Outcome::Interrupted) return false;
        fresh.fullTextReadable = true;
        const auto receipt = EvaluatePresentation(*next, fresh, {});
        if (SealPresentedJob(next, receipt, false, fresh, {})) return false;
        ++fresh.sampleSerial;
        if (SealPresentedJob(next, receipt, true, fresh, {})) return false;
        const auto latest = EvaluatePresentation(*next, fresh, {});
        if (!SealPresentedJob(next, latest, true, fresh, {}) || next ||
            SealPresentedJob(next, latest, true, fresh, {})) return false;
    }
    job.keyContent.reset();
    const auto optional = StartTextReplacement(job, DeliveryMode::TextFallback, job.key.playbackGeneration + 1);
    return optional && !optional->keyContent && !StartTextReplacement(job, DeliveryMode::TextOnlyChosen, 0);
}
}
