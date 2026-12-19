#pragma once
#include "experiment/Revisit/RevisitRules.h"
#include <limits>

namespace experiment::checks {
namespace revisit_test {
using Slot = RevisitSlot;
using Method = RescueMethod;
using Mode = media::DeliveryMode;
using Decision = RevisitDecision;
constexpr RevisitRanges Ranges{3.,4.,7.,5.,6.,10.,false};

inline RevisitSample World() {
    return {1,2,3,4,5,Method::Mixed,true,true,true,true,false,false,false,{9,3,2.5},{8,2,4.5},30.};
}

inline RevisitSegment Teacher() {
    const media::RevisitPlaybackKey key{1,2,3,9,3,4,5,"revisit.teacher.mixed","NAR-0003",2,7};
    const media::VoiceInstanceKey voice{key,13,4,5};
    return {Slot::Teacher,2,{key, RevisitContentId::TeacherMixed, Mode::VoiceAndText,8,3.,voice,2.}};
}
}

inline bool RevisitBranchSelection() {
    using namespace revisit_test;
    using Id = RevisitContentId;
    constexpr struct Route {
        Method method;
        Id crowd, teacher;
        std::string_view crowdId, teacherId;
    } routes[] {
        {Method::Sword,Id::CrowdSword,Id::TeacherSword,"NAR-0001","NAR-0005"},
        {Method::Magic,Id::CrowdMagic,Id::TeacherMagic,"NAR-0002","NAR-0006"},
        {Method::Mixed,Id::CrowdMixed,Id::TeacherMixed,"NAR-0007","NAR-0003"}
    };
    for (const auto& route : routes) {
        const auto crowd = RevisitRules::Describe(route.method,Slot::Crowd);
        const auto teacher = RevisitRules::Describe(route.method,Slot::Teacher);
        const auto nudge = RevisitRules::Describe(route.method,Slot::Nudge);
        if (!crowd || !teacher || !nudge || crowd->keyContent != route.crowd ||
            teacher->keyContent != route.teacher || nudge->keyContent ||
            crowd->segment != route.crowdId || teacher->segment != route.teacherId ||
            nudge->segment != "NAR-0008" || crowd->scene == teacher->scene) return false;
    }
    if (RevisitRules::Describe(static_cast<Method>(99),Slot::Nudge)) return false;
    auto sample = World();
    const auto plan = RevisitRules::EvaluateNudge(sample,Ranges,{},true);
    const auto select = [&](std::optional<Slot> playing) {
        return RevisitRules::SelectNext(sample,Ranges,plan,playing);
    };
    if (select({}) != Slot::Teacher || select(Slot::Nudge) != Slot::Teacher ||
        select(Slot::Crowd) || select(Slot::Teacher)) return false;
    sample.teacherVisible = false;
    if (select({}) != Slot::Crowd || RevisitRules::EvaluateInterruption(sample,Ranges,Teacher())) return false;
    auto strict = Ranges;
    strict.requireSightWhileSpeaking = true;
    if (!RevisitRules::EvaluateInterruption(sample,strict,Teacher())) return false;
    sample.heardTeacher = sample.teacherVisible = true;
    if (select({}) != Slot::Crowd) return false;
    sample.heardCrowd = true;
    return !select({});
}

inline bool RevisitApproachAndNudge() {
    using namespace revisit_test;
    auto sample = World();
    sample.crowd.meters = 10.;
    sample.teacherVisible = false;
    const auto step = [&](RevisitInteractionCursor cursor, bool free = true) {
        return RevisitRules::EvaluateNudge(sample,Ranges,cursor,free);
    };
    if (step({}).next.metTeacher) return false;
    sample.teacherVisible = true;
    const auto near = step({}).next;
    sample.teacher.meters = 4.;
    if (!near.metTeacher || near.approachGeneration != 1 || !step(near).next.metTeacher ||
        step({}).next.metTeacher) return false;
    sample.teacher.meters = 5.;
    const auto exit = step(near);
    if (!exit.nudge || exit.next.metTeacher || exit.next.retryAt != 40. ||
        RevisitRules::SelectNext(sample,Ranges,exit,{}) != Slot::Nudge ||
        step(exit.next).nudge || step(near,false).nudge) return false;
    sample.teacher.meters = 3.;
    const auto again = step(exit.next).next;
    sample.teacher.meters = 5.;
    if (!again.metTeacher || again.approachGeneration != 2 || step(again).nudge) return false;
    sample.now = 40.;
    if (!step(again).nudge) return false;
    sample.unobscured = false;
    const auto lost = step(again);
    if (lost.nudge || lost.next.metTeacher) return false;
    sample.unobscured = true;
    if (step(lost.next).nudge) return false;
    sample.crowd.meters = 5.;
    if (step(again).nudge || !step(again).next.nearCrowd) return false;
    sample.crowd.meters = 10.;
    sample.teacher.meters = 8.;
    if (step(again).nudge) return false;
    auto invalid = Ranges;
    invalid.crowdEnter = invalid.crowdExit;
    if (RevisitRules::ValidRanges(invalid)) return false;
    sample.teacher.meters = std::numeric_limits<double>::quiet_NaN();
    return !step(again).nudge && !RevisitRules::SelectNext(sample,Ranges,exit,{});
}

inline bool RevisitMediaDelivery() {
    using namespace revisit_test;
    auto sample = World();
    auto segment = Teacher();
    auto& job = segment.media;
    media::SubtitleEvidence text{job.key,1,25.,30.,true,1};
    std::optional<media::VoiceEvidence> voice{{*job.voice,26.,29.,false,{}}};
    auto receipt = media::EvaluatePresentation(job,text,voice);
    const auto decide = [&] {
        return RevisitRules::EvaluateDelivery(sample,Ranges,segment,8,receipt,text,voice);
    };
    if (decide() != Decision::Complete) return false;
    const auto interrupts = [&](auto mutate) {
        auto changed = sample;
        mutate(changed);
        return RevisitRules::EvaluateDelivery(changed,Ranges,segment,8,receipt,text,voice) == Decision::Interrupt;
    };
    if (!interrupts([](auto& s) { ++s.run; }) || !interrupts([](auto& s) { ++s.epoch; }) ||
        !interrupts([](auto& s) { ++s.recovery; }) || !interrupts([](auto& s) { ++s.pawn; }) ||
        !interrupts([](auto& s) { ++s.viewport; }) || !interrupts([](auto& s) { ++s.teacher.revision; }) ||
        !interrupts([](auto& s) { ++s.teacher.entity; }) || !interrupts([](auto& s) { s.teacher.meters = 5.; }) ||
        !interrupts([](auto& s) { s.heardTeacher = true; }) || !interrupts([](auto& s) { s.inRevisit = false; }) ||
        !interrupts([](auto& s) { s.controlsBound = false; }) || !interrupts([](auto& s) { s.unobscured = false; }) ||
        !interrupts([](auto& s) { s.branch = Method::Sword; })) return false;
    // Matching text/receipt timestamps do not qualify a future or stale frame.
    sample.now = 29.999;
    if (decide() != Decision::Interrupt) return false;
    sample.now = 30. + RevisitMaximumPaintAge + .001;
    if (decide() != Decision::Interrupt) return false;
    sample.now = 30. + RevisitMaximumPaintAge;
    if (decide() != Decision::Complete) return false;
    sample.now = 30.;
    ++receipt.key.playbackGeneration;
    if (decide() != Decision::Wait) return false;
    receipt.key = job.key;
    ++voice->instance.deviceBindingRevision;
    if (decide() != Decision::Wait) return false;
    voice->instance = *job.voice;
    voice->fault = true;
    receipt = media::EvaluatePresentation(job,text,voice);
    if (decide() != Decision::RestartAsTextFallback) return false;
    sample.voiceMuted = true;
    if (decide() != Decision::RestartAsTextOnly) return false;
    const auto muted = media::StartTextReplacement(job,Mode::TextOnlyChosen,8);
    const auto fallback = media::StartTextReplacement(job,Mode::TextFallback,8);
    if (!muted || !fallback || fallback->voice || fallback->keyContent != job.keyContent) return false;
    job = *muted;
    voice.reset();
    if (decide() != Decision::Wait) return false;
    sample.voiceMuted = false;
    if (decide() != Decision::RestartWithVoice) return false;
    job = *fallback;
    text.key = job.key;
    text.continuousFrom = 29.;
    receipt = media::EvaluatePresentation(job,text,voice);
    if (decide() != Decision::Wait) return false;
    text.sampledAt = sample.now = 32.;
    ++text.sampleSerial;
    receipt = media::EvaluatePresentation(job,text,voice);
    if (decide() != Decision::Complete) return false;
    std::optional<media::MediaJob> live{job};
    if (!media::SealPresentedJob(live,receipt,true,text,{}) ||
        media::SealPresentedJob(live,receipt,true,text,{})) return false;
    segment.slot = Slot::Nudge;
    segment.revision = job.key.contentRevision = 1;
    job.key.contentId = "revisit.teacher.nudge";
    job.key.segmentId = "NAR-0008";
    sample.teacher.meters = 5.;
    if (!RevisitRules::EvaluateInterruption(sample,Ranges,segment)) return false;
    job.keyContent.reset();
    return !RevisitRules::EvaluateInterruption(sample,Ranges,segment);
}

inline bool RevisitReadContinuity() {
    using namespace revisit_test;
    const auto read = [](RevisitReadWindow old, RevisitPaint draw) {
        return RevisitRules::AdvanceRead(old,draw,0.25);
    };
    const auto one = read({},{1,1,7.,true});
    if (!one || read(*one,{1,1,7.1,true}) || read(*one,{2,1,6.9,true}) || read(*one,{2,1,7.1,false})) return false;
    const auto two = read(*one,{2,1,7.2,true});
    if (!two || two->began != 7. || two->interval != 1) return false;
    for (const RevisitPaint draw : {RevisitPaint{4,1,7.3,true},{3,2,7.3,true},{3,1,8.,true}}) {
        const auto reset = read(*two,draw);
        if (!reset || reset->began != draw.at || reset->interval != 2) return false;
    }
    const auto segment = Teacher();
    const auto& job = segment.media;
    media::SubtitleEvidence text{job.key,4,27.,30.,true,2};
    media::VoiceEvidence voice{*job.voice,25.,29.,false,{}};
    auto result = [&] {
        const auto receipt = media::EvaluatePresentation(job,text,voice);
        return RevisitRules::EvaluateDelivery(World(),Ranges,segment,8,receipt,text,voice);
    };
    if (result() != Decision::Interrupt) return false;
    voice.beforeSave = media::ResumedVoiceCoverage{voice.instance,2,24.,27.};
    if (result() != Decision::Complete) return false;
    ++voice.beforeSave->readInterval;
    return result() == Decision::Interrupt;
}
}
