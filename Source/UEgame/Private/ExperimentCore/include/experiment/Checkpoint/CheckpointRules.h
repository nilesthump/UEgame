#pragma once

#include <cstdint>
#include <utility>

namespace experiment::checkpoint {

enum class CommitEvidence { Committed, NotCommitted, Indeterminate, Conflict };
enum class CommitPurpose { InitialBaseline, Checkpoint, RecoveryContinuation, ResultExport, TechnicalTermination };
enum class CommitDecision { Retry, InProgress, Accepted, RecoverPrevious, Pause, PauseExport };

// This belongs to the coordinator's current fault, outside the restored game state.
class RecoveryIncident final {
public:
    RecoveryIncident() = default;
    RecoveryIncident(const RecoveryIncident&) = delete;
    RecoveryIncident& operator=(const RecoveryIncident&) = delete;

    [[nodiscard]] bool ClaimAutomaticRecovery() noexcept {
        if (claimed_) return false;
        claimed_ = true;
        return true;
    }
private:
    bool claimed_{};
};

struct CheckpointRules {
    static constexpr unsigned MaxAttempts = 4;

    static CommitDecision DecideCommitNext(CommitPurpose purpose, CommitEvidence evidence,
                                          unsigned attempt, RecoveryIncident& incident) noexcept {
        if (evidence == CommitEvidence::Committed) return CommitDecision::Accepted;
        if (evidence != CommitEvidence::Conflict && attempt < MaxAttempts) return CommitDecision::Retry;
        if (purpose == CommitPurpose::ResultExport) return CommitDecision::PauseExport;
        if (evidence == CommitEvidence::NotCommitted && purpose == CommitPurpose::Checkpoint &&
            incident.ClaimAutomaticRecovery()) return CommitDecision::RecoverPrevious;
        return CommitDecision::Pause;
    }
};

// Own the encoded bytes for the whole operation. Neither probe nor publication
// may recapture the world, substitute a new commit ID, or start a nested retry.
template <typename Prepared>
class FixedCommitJob final {
public:
    FixedCommitJob(CommitPurpose purpose, Prepared prepared)
        : purpose_(purpose), prepared_(std::move(prepared)) {}
    FixedCommitJob(const FixedCommitJob&) = delete;
    FixedCommitJob& operator=(const FixedCommitJob&) = delete;

    [[nodiscard]] unsigned Attempts() const noexcept { return attempts_; }
    [[nodiscard]] CommitDecision Decision() const noexcept { return decision_; }

    template <typename Probe, typename Publish>
    CommitDecision Attempt(RecoveryIncident& incident, Probe&& probe, Publish&& publish) {
        if (decision_ != CommitDecision::Retry) return decision_;
        decision_ = CommitDecision::InProgress;
        ++attempts_;
        auto evidence = probe(prepared_);
        if (evidence == CommitEvidence::NotCommitted) {
            evidence = publish(prepared_);
            // A failed write/move can still have reached its destination.
            if (evidence == CommitEvidence::NotCommitted || evidence == CommitEvidence::Indeterminate)
                evidence = probe(prepared_);
        }
        decision_ = CheckpointRules::DecideCommitNext(purpose_, evidence, attempts_, incident);
        return decision_;
    }
private:
    const CommitPurpose purpose_;
    const Prepared prepared_;
    unsigned attempts_{};
    CommitDecision decision_{CommitDecision::Retry};
};

}
