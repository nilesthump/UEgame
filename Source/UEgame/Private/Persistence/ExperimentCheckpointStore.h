#pragma once

#include "CoreMinimal.h"
#include "HAL/PlatformFile.h"
#include "experiment/Checkpoint/CheckpointRules.h"

// An immutable value for publication or a freshly decoded generation.
class FExperimentStoredCheckpoint
{
public:
    uint64 GetRunId() const { return RunId; }
    uint64 GetSerial() const { return Serial; }
    FGuid GetCommitId() const { return Commit; }
    FGuid GetCheckpointId() const { return Checkpoint; }
    FGuid GetParent() const { return Parent; }
    FGuid GetRecoverySource() const { return RecoverySource; }
    bool IsTerminal() const { return bTerminal; }
    const TArray<uint8>& GetPayload() const { return Payload; }

private:
    friend class FExperimentCheckpointStore;
    uint64 RunId{}, Serial{};
    FGuid Checkpoint, Commit, Parent, RecoverySource;
    bool bTerminal{};
    TArray<uint8> Payload, Manifest;
};

enum class ECheckpointHistory { Empty, Verified, Indeterminate, Conflict };
struct FCheckpointRunEntry
{
    uint64 Run{};
    ECheckpointHistory History{};
    bool bTerminal{};
};

class FVerifiedCommittedCheckpoint
{
public:
    const FExperimentStoredCheckpoint& Get() const { return Value; }
private:
    friend class FExperimentCheckpointStore;
    explicit FVerifiedCommittedCheckpoint(FExperimentStoredCheckpoint In) : Value(MoveTemp(In)) {}
    FExperimentStoredCheckpoint Value;
};

class FExperimentCheckpointStore final
{
public:
    FExperimentCheckpointStore() = default;
    ~FExperimentCheckpointStore();
    FExperimentCheckpointStore(const FExperimentCheckpointStore&) = delete;
    FExperimentCheckpointStore& operator=(const FExperimentCheckpointStore&) = delete;
    // RunsRoot is the coordinator's ProjectSavedDir()/Experiment/001/Runs,
    // or the explicit isolated directory belonging to a validation request.
    bool AcquireRunLease(const FString& RunsRoot, uint64 InRun);
    bool AcquireExistingRunLease(const FString& RunsRoot,uint64 InRun);
    static bool DiscoverRuns(const FString& RunsRoot,TArray<FCheckpointRunEntry>& Out);
    bool ReserveNewRun(const FString& RunsRoot, uint64& ReservedRunId);
    bool ReserveRecoveryGeneration(uint64 RevokedGeneration,uint64& ReservedGeneration) const;
    void ReleaseRunLease();
    // A zero DesiredCommit selects the latest legal generation in this Run.
    ECheckpointHistory LoadVerified(FGuid DesiredCommit, TOptional<FVerifiedCommittedCheckpoint>& Out) const;
    TOptional<FExperimentStoredCheckpoint> Prepare(TArray<uint8> Payload, bool bTerminal,
                                                  FGuid RecoverySource = {}, FGuid FixedCommitId = {}) const;
    experiment::checkpoint::CommitEvidence ProbeCommit(const FExperimentStoredCheckpoint& Prepared) const;
    experiment::checkpoint::CommitEvidence PublishOnce(const FExperimentStoredCheckpoint& Prepared) const;

private:
    static TArray<uint8> EncodeManifest(const FExperimentStoredCheckpoint& Value);
    ECheckpointHistory ReadGeneration(const FString& Directory, FExperimentStoredCheckpoint& Out) const;
    ECheckpointHistory ReadHistory(TArray<FExperimentStoredCheckpoint>& Ordered) const;
    uint64 RunId{};
    FString CheckpointRoot;
    // A native Win64 handle pins the exact physical writer.lock used by every process.
    void* Lease{};
};
