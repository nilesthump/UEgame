#pragma once

#include "experiment/Checkpoint/CheckpointRules.h"
#include <vector>

namespace experiment::checks {

inline bool CheckpointCommitRules() {
    using namespace checkpoint;
    using Bytes = std::vector<unsigned char>;
    const Bytes frozen{23, 41, 0};
    RecoveryIncident incident;
    unsigned writes{};
    auto absent = [](const Bytes&) { return CommitEvidence::NotCommitted; };
    auto failedWrite = [&](const Bytes& bytes) {
        ++writes;
        return bytes == frozen ? CommitEvidence::NotCommitted : CommitEvidence::Conflict;
    };
    FixedCommitJob<Bytes> save(CommitPurpose::Checkpoint, frozen);
    for (unsigned attempt = 1; attempt <= 4; ++attempt) {
        const auto expected = attempt == 4 ? CommitDecision::RecoverPrevious : CommitDecision::Retry;
        if (save.Attempt(incident, absent, failedWrite) != expected || save.Attempts() != attempt) return false;
    }
    if (save.Attempt(incident, absent, failedWrite) != CommitDecision::RecoverPrevious || writes != 4) return false;

    for (const auto purpose : {CommitPurpose::Checkpoint, CommitPurpose::RecoveryContinuation,
                               CommitPurpose::InitialBaseline, CommitPurpose::ResultExport, CommitPurpose::TechnicalTermination}) {
        FixedCommitJob<Bytes> next(purpose, frozen);
        for (unsigned attempt=0; attempt<4; ++attempt) next.Attempt(incident, absent, failedWrite);
        const auto expected = purpose == CommitPurpose::ResultExport ? CommitDecision::PauseExport : CommitDecision::Pause;
        if (next.Decision() != expected) return false;
    }
    RecoveryIncident newIncident;
    unsigned probes{}, unexpectedWrites{};
    auto unexpected = [&](const Bytes&) { ++unexpectedWrites; return CommitEvidence::NotCommitted; };
    auto uncertain = [](const Bytes&) { return CommitEvidence::Indeterminate; };
    FixedCommitJob<Bytes> unknown(CommitPurpose::Checkpoint, frozen);
    for (unsigned attempt=0; attempt<4; ++attempt) unknown.Attempt(newIncident, uncertain, unexpected);
    if (unknown.Decision() != CommitDecision::Pause || unexpectedWrites) return false;
    FixedCommitJob<Bytes> conflict(CommitPurpose::Checkpoint, frozen);
    auto different = [](const Bytes&) { return CommitEvidence::Conflict; };
    if (conflict.Attempt(newIncident, different, unexpected) != CommitDecision::Pause || unexpectedWrites) return false;

    FixedCommitJob<Bytes> lostReply(CommitPurpose::Checkpoint, frozen);
    auto readBack = [&](const Bytes&) { return ++probes == 1 ? CommitEvidence::NotCommitted : CommitEvidence::Committed; };
    auto published = [&](const Bytes&) {
        if (lostReply.Attempt(newIncident, absent, unexpected) != CommitDecision::InProgress) return CommitEvidence::Conflict;
        return CommitEvidence::Indeterminate;
    };
    if (lostReply.Attempt(newIncident, readBack, published) != CommitDecision::Accepted || probes != 2 ||
        lostReply.Attempts() != 1 || unexpectedWrites) return false;
    FixedCommitJob<Bytes> durable(CommitPurpose::ResultExport, frozen);
    auto verified = [](const Bytes&) { return CommitEvidence::Committed; };
    return durable.Attempt(newIncident, verified, unexpected) == CommitDecision::Accepted && !unexpectedWrites;
}

}
