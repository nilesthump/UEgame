#pragma once
#include "../../../Source/UEgame/Private/Contracts/InputFeedback.h"
#include <initializer_list>

namespace experiment::checks {
inline bool InputFeedbackCorrelation() {
    using namespace diagnostics;
    const ReceivedInput input{{7, 2, 3, 42}, 1, 100};
    CoreProcessing core{input.key, 1, 110, 130};
    StateChange change{input.key, 1, 125, 67, std::nullopt};
    VisibleFeedback feedback{input.key, {3, 1, 9}, 81, change.changeId};
    FrameObservation end{feedback.frame, FrameEvent::Displayed, 1, 200, 5};
    const auto match = [&] { return MatchPresentedFeedback(input, core, change, feedback, end); };
    auto sample = match();
    if (!sample || sample->elapsedNs != 100 || sample->maximumTimingErrorNs != 5 || sample->change.action) return false;
    change.action = CombatActionKey{input.key.run, 4, 2, 7};
    sample = match();
    if (!sample || sample->change.action != change.action || sample->core.exitedNs != 130) return false;
    ++change.action->run;
    if (match()) return false;
    change.action.reset();
    ++change.changeId;
    if (match()) return false;
    --change.changeId;
    core.exitedNs = core.enteredNs - 1;
    if (match()) return false;
    core.exitedNs = 130;
    ++core.input.inputId;
    if (match()) return false;
    core.input = input.key;
    for (const auto event : {FrameEvent::RenderSubmitted, FrameEvent::PresentCalled}) {
        end.event = event;
        if (match()) return false;
    }
    end.event = FrameEvent::Displayed;
    ++feedback.input.controlEpoch;
    if (match()) return false;
    feedback.input = input.key;
    ++end.frame.swapChainGeneration;
    if (match()) return false;
    end.frame = feedback.frame;
    ++end.clockMapping;
    if (match()) return false;
    end.clockMapping = input.clockMapping;
    end.observedNs = input.receivedNs - 1;
    return !match();
}
}
