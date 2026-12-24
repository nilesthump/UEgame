#pragma once
#include "CoreMinimal.h"
#include "Persistence/ExperimentCheckpointStore.h"
#include "Persistence/ExperimentSnapshotCodec.h"
#include "ExperimentRecoveryCoordinator.generated.h"

class AExperimentWorldDirector;
class UExperimentSubsystem;
class UExperimentWorldSnapshotComponent;
class UExperimentCheckpointConfig;
class UExperimentLogWriter;

enum class EExperimentRecoveryState
{
    Detached, AwaitingContinue, Idle, Capture, Commit, Restore, Activate, Export, RecoveryPaused, ExportPaused, Terminal
};

UCLASS()
class UExperimentRecoveryCoordinator final : public UObject
{
    GENERATED_BODY()
public:
    static bool DiscoverRunSelection(const FString& RunsRoot,TArray<FCheckpointRunEntry>& Candidates);
    bool OpenWorld(UExperimentSubsystem* InSession,AExperimentWorldDirector* InDirector,UExperimentWorldSnapshotComponent* InWorld,
        UExperimentCheckpointConfig* InConfig,UExperimentLogWriter* InWriter,const FString& ExperimentRoot,
        uint64 ResumeRun,uint64& OutRun);
    void PumpOperation(experiment::ExperimentMoment BranchNow,double ProcessNow);
    bool RequestCheckpoint();
    bool RequestRecovery();
    bool RetryExport();
    bool RequestNewRun();
    bool RequestTechnicalEnd();
    void CancelForWorld();

    EExperimentRecoveryState GetState() const { return State; }
    uint64 GetCoverGeneration() const
    {
        return RestoreSource && !bTerminal ? SessionKey.generation : 0;
    }
    bool OwnsRunStore(const FExperimentCheckpointStore& Candidate) const
    {
        return State != EExperimentRecoveryState::Detached && &Candidate == &Store;
    }
    bool HasInitialBaseline() const { return bBaseline; }
    bool CanRestoreTerminalWithoutWorld() const { return bTerminal && State != EExperimentRecoveryState::Detached; }
    bool AllowsGameplay() const { return bBaseline && State == EExperimentRecoveryState::Idle; }
    bool CanBeginNewRun() const { return bTerminal && (State == EExperimentRecoveryState::Terminal || State == EExperimentRecoveryState::ExportPaused); }
    const FString& GetLastDiagnostic() const { return LastDiagnostic; }
    FGuid GetPendingEndingCommitId() const { return PendingEnding ? PendingEnding->GetCommitId() : FGuid{}; }
#if WITH_DEV_AUTOMATION_TESTS
    FGuid PendingCheckpointForTest(
        experiment::checkpoint::CommitPurpose Expected = experiment::checkpoint::CommitPurpose::Checkpoint) const
    {
        return State == EExperimentRecoveryState::Commit && CommitJob && CurrentPurpose == Expected
            ? PendingCheckpointIdForTest : FGuid{};
    }
    FGuid PendingCommitForTest() const
    {
        return State == EExperimentRecoveryState::Commit && CommitJob ? PendingCommit : FGuid{};
    }
#endif
    TFunction<bool(experiment::SessionRestoreKey,experiment::ExperimentMoment)> ActivateVerifiedCut;
    TFunction<void(double)> ResumeNormalWorldClock;
    TFunction<void()> BeginNextRun;
    TFunction<bool()> EndAffectedRun;

private:
    using Purpose = experiment::checkpoint::CommitPurpose;
    void Pause(const TCHAR* Reason,bool bExport=false);
    bool BeginRecovery(bool bAutomatic,double ProcessNow,experiment::ExperimentMoment BranchNow);
    void PumpCapture(experiment::ExperimentMoment Now,double ProcessNow);
    void PumpCommit(double ProcessNow,experiment::ExperimentMoment Now);
    bool RetryPreparedEnding(experiment::checkpoint::CommitEvidence Evidence);
    bool CheckTerminalHistory(const FExperimentStoredCheckpoint& Head);
    void PumpRestore(double ProcessNow);
    bool BeginExport();
    void PumpExport();
    void StartCapture(Purpose Why);
    bool NewOperation(uint64& Out);
    EExperimentRecoveryState State = EExperimentRecoveryState::Detached;
    TWeakObjectPtr<UExperimentSubsystem> Session;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<UExperimentWorldSnapshotComponent> World;
    UPROPERTY() TObjectPtr<UExperimentCheckpointConfig> Config;
    UPROPERTY() TObjectPtr<UExperimentLogWriter> Writer;
    FExperimentCheckpointStore Store;
    uint64 Run{}, Sequence{};
    bool bBaseline{}, bTerminal{}, bLoadedFromDisk{}, bRequestedRecovery{}, bBusy{};
    FString ResultsRoot, LastDiagnostic;
    TArray<FString> Diagnostics;
    experiment::checkpoint::RecoveryTimingLedger Ledger;
    TUniquePtr<experiment::checkpoint::RecoveryIncident> Incident;
    Purpose CurrentPurpose{};
    TOptional<experiment::checkpoint::CaptureBarrier> CaptureBarrier;
    experiment::ExperimentMoment CutClock{};
    TSharedPtr<const FCheckpointEnvelope> RestoreSource;
    experiment::checkpoint::RestoreKey RestoreKey{};
    experiment::SessionRestoreKey SessionKey{};
    bool bSessionInstalled{}, bReadyForContinuation{}, bContinuationCommitted{}, bTechnicalEndPending{};
    FGuid LastCommit, LatestRecoverySource;
    experiment::ExperimentPhase LastPhase{experiment::ExperimentPhase::Preparing};
    using FCommitJob = experiment::checkpoint::FixedCommitJob<TSharedRef<const FExperimentStoredCheckpoint>>;
    TUniquePtr<FCommitJob> CommitJob;
    TSharedPtr<const FExperimentStoredCheckpoint> PendingEnding, ConfirmedEnding;
    FGuid PendingCommit;
#if WITH_DEV_AUTOMATION_TESTS
    FGuid PendingCheckpointIdForTest;
#endif
    TOptional<FVerifiedCommittedCheckpoint> ExportSource;
    FGuid ResultId;
    TUniquePtr<experiment::checkpoint::FixedCommitJob<FGuid>> ExportJob;
    std::optional<double> DiscardedAtRecovery;
    double PauseStarted{}, LastCommitSeconds{}, CaptureStarted{}, RecoveryAccountedUntil{};
};
