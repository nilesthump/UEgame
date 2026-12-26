#pragma once
#include "CoreMinimal.h"
#include "Contracts/CheckpointParticipant.h"
#include "experiment/Checkpoint/CheckpointClockRules.h"
class FVerifiedCommittedCheckpoint;

struct FCheckpointDomainSection
{
    experiment::checkpoint::DomainVersion Version;
    // The corresponding domain owner defines and validates its versioned value.
    TArray<uint8> Data;
};

struct FCheckpointEnvelope
{
    static constexpr uint32 CurrentFormat=4;
    uint32 FormatVersion{CurrentFormat};
    FGuid CommitId;
    experiment::ExperimentSessionCheckpoint Session;
    experiment::checkpoint::CaptureBarrier Barrier;
    uint64 SpatialRevision{};
    experiment::ExperimentMoment BranchClock;
    experiment::checkpoint::RecoveryTimingLedger RecoveryTiming;
    FGuid LatestRecoverySource;
    TArray<experiment::checkpoint::EntityVersion> Entities;
    TArray<FCheckpointDomainSection> Domains;
    TArray<FString> Diagnostics;
    FGuid ResultId;
    TArray<uint8> CommittedResultLine;

    bool CanRepresentSession() const
    {
        return FormatVersion && FormatVersion <= CurrentFormat &&
            (FormatVersion >= 4 || (!Session.state.crowdDelivery && !Session.state.teacherDelivery));
    }
};

struct FExperimentSnapshotCodec
{
    // Form the one result line during the stable cut. Export uses the exact
    // stored bytes, including the newline, after the store verifies this commit.
    static bool BuildResultRecord(FCheckpointEnvelope& Value);
    static bool EncodeBundle(const FCheckpointEnvelope& Value, TArray<uint8>& Bytes);
    static bool DecodeAndValidate(const TArray<uint8>& Bytes, FCheckpointEnvelope& Out);
    static bool DecodeVerified(const FVerifiedCommittedCheckpoint& Source, FCheckpointEnvelope& Out);
};
