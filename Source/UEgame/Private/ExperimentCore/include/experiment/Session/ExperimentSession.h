#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <unordered_set>
#include <vector>

namespace experiment {
using RunId = std::uint64_t;
using ActionId = std::uint64_t;
struct ExperimentMoment {
    double engineWorldSeconds{};
    double realSeconds{};
};
enum class ExperimentPhase { Preparing, Rescue, TimeSkip, Ended, Revisit };
struct WorldReadyFact {
    RunId runId{};
    ExperimentMoment occurredAt{};
    std::uint64_t recoveryGeneration{};
};
struct FactContext {
    RunId runId{};
    std::uint64_t sequence{};
    ExperimentMoment occurredAt{};
    std::uint64_t recoveryGeneration{};
};
struct ThreatDiscoveredFact { FactContext context; };
enum class ActionKind { Sword, Magic };
struct ActionUsedFact {
    FactContext context;
    ActionId actionId{};
    ActionKind kind{};
};
struct AttackDirectedAtGoblinFact {
    FactContext context;
    ActionId actionId{};
};
using BatchId = std::uint64_t;
struct AftermathObservedFact { FactContext context; };
// Host asserts all required facts and damage in this batch have been delivered.
// Missing entities must produce valid=false, never implicit death.
struct EncounterSnapshot {
    RunId runId{};
    BatchId batchId{};
    bool valid{};
    bool playerAlive{};
    bool childAlive{};
    bool allFiveThreatsDead{};
    std::uint64_t recoveryGeneration{};
};
struct SettlementCompletedFact {
    FactContext context;
    BatchId batchId{};
    bool allFactsDelivered{};
};
enum class RescueDecision { Continue, AwaitAftermath, Failed, Succeeded, MissingMethod };
enum class RescueMethod { Sword, Magic, Mixed };
namespace media {
enum class DeliveryMode { VoiceAndText, TextOnlyChosen, TextFallback };
}
// Retain the sealed job's policy and identity, never its runtime handles.
struct DeliveryRecord {
    media::DeliveryMode mode{};
    std::uint64_t policyRevision{}, playbackGeneration{}, recoveryGeneration{};
    bool operator==(const DeliveryRecord&) const = default;
    [[nodiscard]] bool IsValid() const noexcept {
        using Mode = media::DeliveryMode;
        return policyRevision && playbackGeneration &&
            (mode == Mode::VoiceAndText || mode == Mode::TextOnlyChosen || mode == Mode::TextFallback);
    }
};
// Values correspond to the stable narrative catalog IDs.
enum class RevisitContentId { CrowdSword = 1, CrowdMagic = 2, TeacherMixed = 3,
    TeacherSword = 5, TeacherMagic = 6, CrowdMixed = 7 };
struct ExperimentFlowRules final {
    static RescueDecision EvaluateRescue(const EncounterSnapshot& snapshot,
        bool threatObserved, bool aftermathObserved, bool hasMethod) noexcept;
};
enum class EffectKind { RequestStableSnapshot, StopRescue, BeginTimeSkip, StopRun, RestoreControl, ResumeTimeSkip };
enum class SkipMilestone { EnvironmentSettled, TownPrepared, TransitionFinished };
struct ExperimentEffect {
    RunId runId{};
    ExperimentPhase phase{};
    EffectKind kind{};
    std::uint64_t requestId{};
    std::uint64_t recoveryGeneration{};
    bool operator==(const ExperimentEffect&) const = default;
};
struct ExperimentStepEffects {
    bool accepted{};
    RescueDecision decision{RescueDecision::Continue};
    std::vector<ExperimentEffect> commands;
};
struct RescueResult {
    bool succeeded{};
    bool playerDied{};
    bool childDied{};
    std::optional<RescueMethod> method;
    ExperimentMoment closedAt{};
    std::optional<double> elapsedRealSeconds;
};
struct ExperimentViewProjection {
    RunId runId{};
    ExperimentPhase phase{ExperimentPhase::Preparing};
    std::optional<ExperimentMoment> worldStartedAt;
    std::optional<ExperimentMoment> threatDiscoveredAt;
    std::optional<ExperimentMoment> firstAttackAt;
    bool swordUsed{};
    bool magicUsed{};
    std::optional<ExperimentMoment> revisitStartedAt;
    bool crowdContentDelivered{};
    bool teacherRecallDelivered{};
    std::optional<ExperimentMoment> revisitCompletedAt;
    std::uint64_t recoveryGeneration{};
};
// Stable logical values for the A11 codec. Runtime handles, outstanding Ready
// receipts and pending dispatch permissions do not survive recovery.
struct ExperimentRunState {
    RunId runId{};
    ExperimentPhase phase{ExperimentPhase::Preparing};
    std::optional<ExperimentMoment> worldStartedAt;
    std::optional<FactContext> discovery;
    std::optional<FactContext> firstAttack;
    std::optional<ExperimentMoment> revisitStartedAt;
    bool crowdContentDelivered{};
    bool teacherRecallDelivered{};
    std::optional<ExperimentMoment> revisitCompletedAt;
    bool aftermathObserved{};
    std::optional<RescueResult> rescueResult;
    bool swordUsed{};
    bool magicUsed{};
    std::optional<ExperimentMoment> technicallyEndedAt;
    // Older checkpoints retain the delivered bits without a known media mode.
    std::optional<DeliveryRecord> crowdDelivery, teacherDelivery;
};
struct SessionCaptureKey {
    RunId run{};
    std::uint64_t generation{}, capture{};
    bool operator==(const SessionCaptureKey&) const = default;
};
struct SessionRestoreKey {
    SessionCaptureKey source;
    std::uint64_t generation{}, operation{};
    bool operator==(const SessionRestoreKey&) const = default;
};
struct ExperimentSessionCheckpoint {
    SessionCaptureKey source;
    ExperimentRunState state;
    std::unordered_set<std::uint64_t> acceptedSequences;
    std::unordered_set<ActionId> directedActions;
    std::vector<ActionUsedFact> usedActions;
    BatchId lastSettledBatch{};
    std::uint64_t latestFactSequence{};
    std::optional<ExperimentMoment> latestFactMoment;
    std::uint64_t lastPlaybackGeneration{}, nextRequestId{};
};
// The only owner of experimental state; world readiness is supplied by the host.
class ExperimentSession final {
public:
    explicit ExperimentSession(RunId runId) noexcept;
    // Host checks its world binding, then consumes immediately before execution.
    // Consumption grants dispatch only; it is never a completion receipt.
    bool TryConsumeEffect(const ExperimentEffect& effect);
    void InvalidatePendingEffects() noexcept;
    bool EndForTechnicalFault(ExperimentMoment at);
    bool NotifyWorldReady(const WorldReadyFact& fact) noexcept;
    bool NotifyThreatDiscovered(const ThreatDiscoveredFact& fact);
    bool NotifyActionUsed(const ActionUsedFact& fact);
    bool NotifyAttackAtGoblin(const AttackDirectedAtGoblinFact& fact);
    ExperimentStepEffects NotifyAftermathObserved(const AftermathObservedFact& fact);
    // A complete step with no new executions can move the checkpoint cursor
    // without allocating a fact identity. Other steps require NotifyBatchSettled.
    [[nodiscard]] std::optional<RescueDecision> TryAdvanceQuietBatch(
        const EncounterSnapshot& snapshot, ExperimentMoment at) noexcept;
    ExperimentStepEffects NotifyBatchSettled(const SettlementCompletedFact& fact,
        const EncounterSnapshot& snapshot);
    ExperimentStepEffects NotifySkipReady(const FactContext& context, std::uint64_t token, SkipMilestone milestone);
    bool NotifyControlRestored(const FactContext& context, std::uint64_t token);
    [[nodiscard]] std::optional<RescueResult> RescueOutcome() const noexcept { return state_.rescueResult; }
    // The host seals a continuously presented, identity-checked key segment before reporting it.
    ExperimentStepEffects NotifyRevisitContentDelivered(const FactContext& context,
        RevisitContentId content, std::uint64_t playbackGeneration,
        std::optional<DeliveryRecord> delivery = std::nullopt);
    [[nodiscard]] ExperimentViewProjection View() const noexcept;
    [[nodiscard]] std::optional<ExperimentSessionCheckpoint> CaptureCheckpoint(SessionCaptureKey key) const;
    [[nodiscard]] bool ValidateCheckpoint(const ExperimentSessionCheckpoint& value, SessionRestoreKey key) const;
    // B12 calls after it has verified the committed envelope and closed all host
    // admissions. A terminal checkpoint restores only the result.
    bool CommitCheckpointRestore(const ExperimentSessionCheckpoint& value, SessionRestoreKey key);
    // The persistence host calls these only while its run lease proves the
    // durable head is still playable and the in-memory ending was unpublished.
    [[nodiscard]] bool ValidateUnpublishedTerminalRecovery(const ExperimentSessionCheckpoint& value, SessionRestoreKey key) const;
    bool CommitUnpublishedTerminalRecovery(const ExperimentSessionCheckpoint& value, SessionRestoreKey key);
    // The coordinator supplies this receipt only after local readiness AND its
    // durable recovery continuation have been verified for this operation.
    ExperimentStepEffects ActivateRecoveredCheckpoint(SessionRestoreKey committedAndReady);
    [[nodiscard]] std::uint64_t RecoveryGeneration() const noexcept { return recoveryGeneration_; }
private:
    bool ValidateRestoreSource(const ExperimentSessionCheckpoint& value, SessionRestoreKey key) const;
    void InstallCheckpoint(const ExperimentSessionCheckpoint& value, SessionRestoreKey key);
    bool AcceptContext(const FactContext& context);
    void RefreshUsage() noexcept;
    ExperimentRunState state_;
    std::uint64_t recoveryGeneration_{};
    std::optional<SessionRestoreKey> awaitingActivation_;
    // Rescue-local deduplication and usage metadata, not a world-state copy.
    std::unordered_set<std::uint64_t> acceptedSequences_;
    std::unordered_set<ActionId> directedActions_;
    std::vector<ActionUsedFact> usedActions_;
    BatchId lastSettledBatch_{};
    std::uint64_t latestFactSequence_{};
    std::optional<ExperimentMoment> latestFactMoment_;
    void ClearRescueCaches();
    ExperimentEffect IssueEffect(EffectKind kind);
    bool MatchesTransition(const FactContext& context, std::uint64_t token) const;
    std::uint64_t lastPlaybackGeneration_{};
    std::uint64_t transitionToken_{};
    std::array<std::optional<FactContext>, 3> skipReady_{};
    bool restoreDispatched_{};
    std::uint64_t nextRequestId_{1};
    std::vector<ExperimentEffect> pendingEffects_;
};
}
