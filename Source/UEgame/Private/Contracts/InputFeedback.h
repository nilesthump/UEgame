#pragma once
#include <cstdint>
#include <optional>

namespace experiment::diagnostics {
// Diagnostic values travel alongside an accepted input. They do not decide
// acceptance, add a wait, or publish a Session fact.
struct InputKey {
    std::uint64_t run{}, recoveryGeneration{}, controlEpoch{}, inputId{};
    bool operator==(const InputKey&) const = default;
};
struct PresentedFrameKey {
    std::uint64_t viewportBinding{}, swapChainGeneration{}, presentId{};
    bool operator==(const PresentedFrameKey&) const = default;
};
// Times are mapped into the same monotonic nanosecond clock by the observer.
// clockMapping identifies the calibration for the entire sample.
struct ReceivedInput {
    InputKey key;
    std::uint64_t clockMapping{}, receivedNs{};
};
// Copy the identity assigned by CombatWorld only after an attack was created.
struct CombatActionKey {
    std::uint64_t run{}, sourceEntity{}, sourceGeneration{}, actionSerial{};
    bool operator==(const CombatActionKey&) const = default;
};
struct CoreProcessing {
    InputKey input;
    std::uint64_t clockMapping{}, enteredNs{}, exitedNs{};
};
struct StateChange {
    InputKey input;
    std::uint64_t clockMapping{}, changedNs{}, changeId{};
    std::optional<CombatActionKey> action;
};
struct VisibleFeedback {
    InputKey input;
    PresentedFrameKey frame;
    std::uint64_t feedbackId{}; // The first frame carrying this input's corresponding visible change.
    std::uint64_t changeId{};
};
enum class FrameEvent { RenderSubmitted, PresentCalled, Displayed };
struct FrameObservation {
    PresentedFrameKey frame;
    FrameEvent event{};
    std::uint64_t clockMapping{}, observedNs{}, maximumTimingErrorNs{};
};
struct InputToPresentSample {
    ReceivedInput received;
    CoreProcessing core;
    StateChange change;
    VisibleFeedback feedback;
    FrameObservation displayed;
    std::uint64_t elapsedNs{}, maximumTimingErrorNs{};
};

// B15 records unmatched inputs and observations separately. A submission or
// an uncorrelated display event cannot supply an end-to-end duration.
[[nodiscard]] inline std::optional<InputToPresentSample> MatchPresentedFeedback(
    const ReceivedInput& start, const CoreProcessing& core, const StateChange& change,
    const VisibleFeedback& feedback, const FrameObservation& end) noexcept {
    if (!start.key.run || !start.key.inputId || start.key != core.input || start.key != change.input ||
        start.key != feedback.input || !feedback.feedbackId || !change.changeId || feedback.changeId != change.changeId ||
        !feedback.frame.viewportBinding || !feedback.frame.swapChainGeneration || !feedback.frame.presentId ||
        feedback.frame != end.frame || end.event != FrameEvent::Displayed || !start.clockMapping ||
        start.clockMapping != core.clockMapping || start.clockMapping != change.clockMapping ||
        start.clockMapping != end.clockMapping || core.enteredNs < start.receivedNs || core.exitedNs < core.enteredNs ||
        change.changedNs < core.enteredNs || end.observedNs < change.changedNs || end.observedNs < core.exitedNs)
        return std::nullopt;
    if (change.action && (change.action->run != start.key.run || !change.action->sourceEntity ||
                          !change.action->actionSerial)) return std::nullopt;
    return InputToPresentSample{start, core, change, feedback, end, end.observedNs - start.receivedNs, end.maximumTimingErrorNs};
}
}
