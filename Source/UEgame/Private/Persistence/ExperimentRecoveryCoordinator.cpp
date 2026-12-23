#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "Persistence/ExperimentCheckpointConfig.h"
#include "Persistence/ExperimentLogWriter.h"
#include "Misc/Paths.h"

using namespace experiment;
using namespace experiment::checkpoint;
using StateType = EExperimentRecoveryState;

bool UExperimentRecoveryCoordinator::CheckTerminalHistory(const FExperimentStoredCheckpoint& Head)
{
    if (!ConfirmedEnding)
    {
        if (Head.IsTerminal()) ConfirmedEnding=MakeShared<FExperimentStoredCheckpoint>(Head);
        return true;
    }
    return Head.IsTerminal() && Head.GetRunId()==ConfirmedEnding->GetRunId() &&
        Head.GetCommitId()==ConfirmedEnding->GetCommitId() && Head.GetCheckpointId()==ConfirmedEnding->GetCheckpointId() &&
        Head.GetSerial()==ConfirmedEnding->GetSerial() && Head.GetParent()==ConfirmedEnding->GetParent() &&
        Head.GetRecoverySource()==ConfirmedEnding->GetRecoverySource() && Head.GetPayload()==ConfirmedEnding->GetPayload();
}

bool UExperimentRecoveryCoordinator::DiscoverRunSelection(const FString& RunsRoot,TArray<FCheckpointRunEntry>& Candidates)
{
    if (!FExperimentCheckpointStore::DiscoverRuns(RunsRoot,Candidates)) return false;
    for (auto& Candidate : Candidates)
    {
        if (Candidate.History!=ECheckpointHistory::Verified) continue;
        FExperimentCheckpointStore Reader;
        Candidate.bTerminal=false;
        Candidate.History=ECheckpointHistory::Indeterminate;
        if (!Reader.AcquireExistingRunLease(RunsRoot,Candidate.Run)) continue;
        TOptional<FVerifiedCommittedCheckpoint> Head;
        Candidate.History=Reader.LoadVerified({},Head);
        if (Candidate.History!=ECheckpointHistory::Verified) continue;
        FCheckpointEnvelope Current;
        if (Head && FExperimentSnapshotCodec::DecodeVerified(*Head,Current)) Candidate.bTerminal=Head->Get().IsTerminal();
        else Candidate.History=ECheckpointHistory::Conflict;
    }
    return true;
}

bool UExperimentRecoveryCoordinator::OpenWorld(UExperimentSubsystem* InSession,AExperimentWorldDirector* InDirector,
    UExperimentWorldSnapshotComponent* InWorld,UExperimentCheckpointConfig* InConfig,UExperimentLogWriter* InWriter,
    const FString& Root,uint64 ResumeRun,uint64& OutRun)
{
    OutRun = 0;
    if (State != StateType::Detached || !IsValid(InSession) || !IsValid(InDirector) || !IsValid(InWorld) ||
        !IsValid(InConfig) || !InConfig->ValidateConfig() || !IsValid(InWriter) || Root.IsEmpty()) return false;
    uint64 Selected = ResumeRun;
    const FString Runs = Root / TEXT("Runs");
    if (Selected ? !Store.AcquireExistingRunLease(Runs,Selected) : !Store.ReserveNewRun(Runs,Selected)) return false;
    Session = InSession; Director = InDirector; World = InWorld; Config = InConfig; Writer = InWriter;
    Incident = MakeUnique<RecoveryIncident>();
    ResultsRoot = Root / TEXT("Results"); Run = Selected; OutRun = Run;
    if (ResumeRun)
    {
        bLoadedFromDisk = true;
        TOptional<FVerifiedCommittedCheckpoint> Head;
        FCheckpointEnvelope Verified;
        if (Store.LoadVerified({},Head) != ECheckpointHistory::Verified || !Head || !CheckTerminalHistory(Head->Get()) ||
            !FExperimentSnapshotCodec::DecodeVerified(*Head,Verified))
            Pause(TEXT("无法确认此轮完整的最新存档"));
        else
        {
            State = StateType::AwaitingContinue;
            bRequestedRecovery = bTerminal = Head->Get().IsTerminal();
        }
    }
    else StartCapture(Purpose::InitialBaseline);
    return true;
}

bool UExperimentRecoveryCoordinator::NewOperation(uint64& Out)
{
    if (Sequence == MAX_uint64) { Pause(TEXT("操作编号已用尽")); return false; }
    Out = ++Sequence;
    return true;
}

void UExperimentRecoveryCoordinator::Pause(const TCHAR* Reason,bool bExport)
{
    State = bExport ? StateType::ExportPaused : StateType::RecoveryPaused;
    LastDiagnostic = Reason;
    if (Config && Diagnostics.Num() < Config->MaxDiagnostics) Diagnostics.Add(LastDiagnostic);
    else LastDiagnostic = TEXT("诊断缓冲区已满：") + LastDiagnostic;
}

void UExperimentRecoveryCoordinator::StartCapture(Purpose Why)
{
    CurrentPurpose = Why;
    CaptureBarrier.Reset();
    State = StateType::Capture;
}

bool UExperimentRecoveryCoordinator::RequestCheckpoint()
{
    if (!AllowsGameplay()) return false;
    StartCapture(Purpose::Checkpoint);
    return true;
}

bool UExperimentRecoveryCoordinator::RequestRecovery()
{
    if (bBusy || bRequestedRecovery || !Config ||
        (State != StateType::RecoveryPaused && State != StateType::AwaitingContinue)) return false;
    if (ConfirmedEnding && !PendingEnding)
    {
        TOptional<FVerifiedCommittedCheckpoint> Head;
        if (!bLoadedFromDisk || Store.LoadVerified({},Head)!=ECheckpointHistory::Verified ||
            !Head || !CheckTerminalHistory(Head->Get())) return false;
        bRequestedRecovery=true;
        return true;
    }
    if (State == StateType::RecoveryPaused)
    {
        if (PendingEnding)
        {
            const auto Evidence = Store.ProbeCommit(*PendingEnding);
            if (ConfirmedEnding.IsValid() || Evidence != CommitEvidence::NotCommitted || CurrentPurpose == Purpose::TechnicalTermination)
                return RetryPreparedEnding(Evidence);
        }
        if (CurrentPurpose == Purpose::TechnicalTermination) return RequestTechnicalEnd();
    }
    if (Diagnostics.Num() >= Config->MaxDiagnostics) return false;
    if (bReadyForContinuation && RestoreSource)
    {
        TOptional<FVerifiedCommittedCheckpoint> Head;
        if (Store.LoadVerified({},Head) != ECheckpointHistory::Verified || !Head) return false;
        if (Head->Get().GetCommitId() == PendingCommit && Head->Get().GetRecoverySource() == RestoreSource->CommitId)
        {
            bContinuationCommitted = true;
            State = StateType::Activate;
            return true;
        }
        if (bContinuationCommitted || Head->Get().GetCommitId() != RestoreSource->CommitId) return false;
        World->ReleaseFreeze(true);
        if (!World->VerifyRestoredCut(false)) return false;
        StartCapture(Purpose::RecoveryContinuation);
        return true;
    }
    if (RestoreSource && bSessionInstalled && !bReadyForContinuation && !bTerminal)
    {
        State = StateType::Restore;
        return true;
    }
    bRequestedRecovery = true;
    return true;
}

void UExperimentRecoveryCoordinator::PumpOperation(ExperimentMoment Now,double ProcessNow)
{
    if (State == StateType::Detached || bBusy || !Session.IsValid() || !Director.IsValid() || !World.IsValid() ||
        !Session->IsCurrentBinding(Director.Get(),Run)) return;
    TGuardValue<bool> Guard(bBusy,true);
    if (!FMath::IsFinite(ProcessNow) || ProcessNow < 0 || !FMath::IsFinite(Now.realSeconds) ||
        !FMath::IsFinite(Now.engineWorldSeconds) || Now.realSeconds < 0 || Now.engineWorldSeconds < 0)
    { Pause(TEXT("本进程时钟采样无效")); return; }
    if (bRequestedRecovery)
    {
        bRequestedRecovery = false;
        BeginRecovery(false,ProcessNow,Now);
        return;
    }
    // A resumed world stays closed from the first install through activation.
    // Recheck on every pump: resizing or replacing the local viewport revokes its paint.
    const uint64 Cover = GetCoverGeneration();
    if (Cover && !Director->CanAdvanceUnderCover(Cover)) return;
    switch (State)
    {
    case StateType::Idle:
    {
        const auto View = Session->View();
        if (View && (View->phase != LastPhase || ProcessNow-LastCommitSeconds >= Config->IntervalSeconds))
            StartCapture(Purpose::Checkpoint);
        break;
    }
    case StateType::Capture: PumpCapture(Now,ProcessNow); break;
    case StateType::Commit: PumpCommit(ProcessNow,Now); break;
    case StateType::Restore: PumpRestore(ProcessNow); break;
    case StateType::Activate:
        if (!World->VerifyRestoredCut(true))
        {
            if (!World->VerifyRestoredCut(false)) Pause(TEXT("继续点已保存，世界绑定尚未重新就绪"));
            break;
        }
        World->ReleaseFreeze();
        if (!ActivateVerifiedCut || !ActivateVerifiedCut(SessionKey,RestoreSource->BranchClock))
        { Pause(TEXT("未能开放已保存的恢复继续点")); break; }
        World->FinishRestore();
        Ledger.knownRecoverySeconds += FMath::Max(0.,ProcessNow-RecoveryAccountedUntil);
        RestoreSource.Reset(); bSessionInstalled = false; bReadyForContinuation = false; bContinuationCommitted = false;
        Incident = MakeUnique<RecoveryIncident>();
        State = StateType::Idle;
        break;
    case StateType::Export: PumpExport(); break;
    default: break;
    }
}

void UExperimentRecoveryCoordinator::PumpCapture(ExperimentMoment Now,double ProcessNow)
{
    const auto View = Session->View();
    if (!View) { Pause(TEXT("轮次已卸载")); return; }
    // A later tick (including a deferred freeze) must still describe the cut
    // that was rebuilt. Freezing first could mask a lost binding or media gate.
    if (CurrentPurpose == Purpose::RecoveryContinuation && !World->VerifyRestoredCut(true))
    {
        Pause(TEXT("续存前恢复状态发生变化，请重新验证世界绑定"));
        return;
    }
    if (!CaptureBarrier)
    {
        uint64 Id{};
        if (!NewOperation(Id)) return;
        const auto Core = Session->CaptureSession(Director.Get(),{Run,View->recoveryGeneration,Id});
        if (!Core) return; // The accepted effect batch must drain before capture.
        CutClock = CurrentPurpose == Purpose::RecoveryContinuation ? RestoreSource->BranchClock : Now;
        CaptureStarted = ProcessNow;
        CaptureBarrier = experiment::checkpoint::CaptureBarrier{Run,View->recoveryGeneration,Id,Id,
            Core->lastSettledBatch,CutClock.engineWorldSeconds};
    }
    const auto Step = World->TryFreezeBoundary(View->phase,*CaptureBarrier);
    if (Step == StepResult::Deferred) return;
    if (Step != StepResult::Done) { Pause(TEXT("世界未能提供完整的冻结证明")); return; }
    const auto& B = *CaptureBarrier;
    auto Core = Session->CaptureSession(Director.Get(),{Run,B.recoveryGeneration,B.captureId});
    if (!Core || Core->lastSettledBatch != B.stableBatch)
    { World->ReleaseFreeze(); CaptureBarrier.Reset(); return; }
    FCheckpointEnvelope E;
    E.CommitId = FGuid::NewGuid(); E.Session = std::move(*Core); E.Barrier = B;
    E.RecoveryTiming = Ledger; E.BranchClock = CutClock; E.Diagnostics = Diagnostics;
    E.LatestRecoverySource = LatestRecoverySource;
    if (!World->CaptureWorld(E) || E.Entities.Num() > Config->MaxEntities)
    { Pause(TEXT("同一冻结切点缺少有效领域值")); return; }
    const bool Terminal = E.Session.state.phase == ExperimentPhase::Ended;
    if (Terminal)
    {
        E.ResultId = FGuid::NewGuid();
        if (!FExperimentSnapshotCodec::BuildResultRecord(E)) { Pause(TEXT("终态结果不完整")); return; }
    }
    TArray<uint8> Bytes;
    if (!FExperimentSnapshotCodec::EncodeBundle(E,Bytes) || Bytes.Num() > Config->MaxBundleBytes)
    { Pause(TEXT("完整快照编码或容量检查失败")); return; }
    const FGuid Recovery = RestoreSource && bReadyForContinuation && (CurrentPurpose == Purpose::RecoveryContinuation ||
        CurrentPurpose == Purpose::TechnicalTermination) ? RestoreSource->CommitId : FGuid();
    auto Prepared = Store.Prepare(MoveTemp(Bytes),Terminal,Recovery,E.CommitId);
    if (!Prepared) { Pause(TEXT("无法确认存档发布链")); return; }
    PendingCommit = E.CommitId;
#if WITH_DEV_AUTOMATION_TESTS
    PendingCheckpointIdForTest = Prepared->GetCheckpointId();
#endif
    const TSharedRef<const FExperimentStoredCheckpoint> Value = MakeShared<FExperimentStoredCheckpoint>(MoveTemp(*Prepared));
    if (Terminal) PendingEnding = Value;
    CommitJob = MakeUnique<FCommitJob>(CurrentPurpose,Value);
    State = StateType::Commit;
}

void UExperimentRecoveryCoordinator::PumpCommit(double ProcessNow,ExperimentMoment Now)
{
    auto Decision = CommitDecision::Accepted;
    if (CommitJob && CommitJob->Decision() == CommitDecision::Retry)
    {
        Decision = CommitJob->Attempt(*Incident,
            [this](const auto& P){ return Store.ProbeCommit(*P); },
            [this](const auto& P){ return Store.PublishOnce(*P); });
        // A later missing manifest cannot revoke an already witnessed ending.
        if (Decision == CommitDecision::Accepted && PendingEnding) ConfirmedEnding=PendingEnding;
        // Reopen and decode the durable head on the next pump, keeping the world closed.
        if (Decision == CommitDecision::Retry || Decision == CommitDecision::Accepted) return;
    }
    CommitJob.Reset();
    if (Decision == CommitDecision::RecoverPrevious)
    {
        Pause(TEXT("本次存档经四次尝试均未提交"));
        if (Diagnostics.Num() < Config->MaxDiagnostics) BeginRecovery(true,ProcessNow,Now);
        return;
    }
    if (Decision != CommitDecision::Accepted) { Pause(TEXT("存档冲突或提交状态无法确认")); return; }
    TOptional<FVerifiedCommittedCheckpoint> Verified;
    FCheckpointEnvelope E;
    if (Store.LoadVerified({},Verified) != ECheckpointHistory::Verified || !Verified ||
        Verified->Get().GetCommitId() != PendingCommit ||
        !CheckTerminalHistory(Verified->Get()) ||
        !FExperimentSnapshotCodec::DecodeVerified(*Verified,E))
    { Pause(TEXT("继续点发布后整代复核失败")); return; }
    LastCommit = PendingCommit;
    PendingEnding.Reset();
    LastPhase = E.Session.state.phase; LastCommitSeconds = ProcessNow; bBaseline = true;
    bTerminal = Verified->Get().IsTerminal();
    if (CurrentPurpose == Purpose::RecoveryContinuation)
    { bContinuationCommitted = true; State = StateType::Activate; return; }
    if (ResumeNormalWorldClock) ResumeNormalWorldClock(CutClock.engineWorldSeconds);
    World->ReleaseFreeze(bTerminal); CaptureBarrier.Reset();
    if (bTerminal) BeginExport();
    else State = StateType::Idle;
}

bool UExperimentRecoveryCoordinator::BeginRecovery(bool bAutomatic,double ProcessNow,ExperimentMoment BranchNow)
{
    TOptional<FVerifiedCommittedCheckpoint> Head;
    FCheckpointEnvelope E;
    if (Store.LoadVerified({},Head) != ECheckpointHistory::Verified || !Head ||
        !CheckTerminalHistory(Head->Get()) ||
        !FExperimentSnapshotCodec::DecodeVerified(*Head,E))
    { Pause(TEXT("未找到可验证的合法恢复点")); return false; }
    const auto View = Session->View();
    if (!View) return false;
    const uint64 Old = FMath::Max<uint64>(View->recoveryGeneration,E.Session.source.generation);
    uint64 Op{};
    if (Old == MAX_uint64 || !NewOperation(Op)) { Pause(TEXT("恢复编号已用尽")); return false; }
    uint64 Generation=Old+1;
    if (!Head->Get().IsTerminal() && !Store.ReserveRecoveryGeneration(Old,Generation))
    { Pause(TEXT("无法在本轮存储中预留新的恢复代次")); return false; }
    const SessionRestoreKey Key{E.Session.source,Generation,Op};
    if (!Session->ValidateVerifiedSessionRestore(Director.Get(),Store,E.CommitId,Key))
    { Pause(TEXT("核心拒绝此已验证恢复来源")); return false; }
    PendingEnding.Reset();
    const bool FrozenAtFault = CaptureBarrier.IsSet() && !bLoadedFromDisk;
    const auto DiscardEnd = FrozenAtFault ? CutClock : BranchNow;
    CaptureBarrier.Reset(); CommitJob.Reset();
    if (bLoadedFromDisk)
    {
        Ledger = E.RecoveryTiming;
        LatestRecoverySource = E.LatestRecoverySource;
        if (Diagnostics.IsEmpty()) Diagnostics = E.Diagnostics;
        if (!Head->Get().IsTerminal() && Diagnostics.Num() >= Config->MaxDiagnostics)
        { Pause(TEXT("存档诊断容量已满")); return false; }
    }
    LastCommit = E.CommitId; SessionKey = Key;
    RestoreKey = {Run,Key.source.capture,Op,Key.generation,Generation};
    bTerminal = Head->Get().IsTerminal();
    if (bTerminal)
    {
        if (!Session->InstallVerifiedSessionRestore(Director.Get(),Store,E.CommitId,Key))
        { Pause(TEXT("已提交终态安装失败")); return false; }
        bLoadedFromDisk = false; bBaseline = true;
        return BeginExport();
    }
    World->ReleaseFreeze(true); World->FinishRestore();
    const bool KnownDiscard = !bLoadedFromDisk && DiscardEnd.realSeconds >= E.BranchClock.realSeconds;
    DiscardedAtRecovery = KnownDiscard ? std::optional<double>(DiscardEnd.realSeconds-E.BranchClock.realSeconds) : std::nullopt;
    PauseStarted = FrozenAtFault ? CaptureStarted : ProcessNow;
    bReadyForContinuation = false; bSessionInstalled = false; bContinuationCommitted = false;
    RestoreSource = MakeShared<FCheckpointEnvelope>(MoveTemp(E));
    if (!World->PrepareRestore(RestoreSource,RestoreKey,View->recoveryGeneration))
    { Pause(TEXT("领域预检拒绝来源，恢复尚未安装")); return false; }
    bLoadedFromDisk = false;
    State = StateType::Restore;
    return true;
}

void UExperimentRecoveryCoordinator::PumpRestore(double ProcessNow)
{
    if (!bSessionInstalled)
    {
        if (!Session->InstallVerifiedSessionRestore(Director.Get(),Store,RestoreSource->CommitId,SessionKey))
        { Pause(TEXT("当前租约复核或核心安装失败")); return; }
        bSessionInstalled = true;
    }
    const auto Step = World->ApplyNextRestoreStep();
    if (Step == StepResult::Deferred) return;
    if (Step != StepResult::Done || !World->VerifyRestoredCut(false))
    { Pause(TEXT("领域装入或实际绑定验证尚未完成")); return; }
    if (!Ledger.Add(DiscardedAtRecovery,ProcessNow-PauseStarted)) { Pause(TEXT("恢复计时无效")); return; }
    RecoveryAccountedUntil = ProcessNow;
    LatestRecoverySource = RestoreSource->CommitId;
    bReadyForContinuation = true;
    if (bTechnicalEndPending)
    {
        if (!EndAffectedRun || !EndAffectedRun()) { Pause(TEXT("无法从已验证的恢复切点结束本轮")); return; }
        World->FinishRestore();
        bTechnicalEndPending = false;
        StartCapture(Purpose::TechnicalTermination);
        return;
    }
    StartCapture(Purpose::RecoveryContinuation);
}

bool UExperimentRecoveryCoordinator::BeginExport()
{
    ExportSource.Reset();
    FCheckpointEnvelope E;
    if (Store.LoadVerified({},ExportSource) != ECheckpointHistory::Verified || !ExportSource ||
        !ExportSource->Get().IsTerminal() || !CheckTerminalHistory(ExportSource->Get()) ||
        !FExperimentSnapshotCodec::DecodeVerified(*ExportSource,E))
    { Pause(TEXT("无法验证待导出的正式结果"),true); return false; }
    ResultId = E.ResultId;
    ExportJob = MakeUnique<FixedCommitJob<FGuid>>(Purpose::ResultExport,ResultId);
    State = StateType::Export;
    return true;
}
void UExperimentRecoveryCoordinator::PumpExport()
{
    const auto Decision = ExportJob->Attempt(*Incident,
        [this](FGuid Id){return Writer->ProbeExport(*ExportSource,Id,ResultsRoot);},
        [this](FGuid Id){return Writer->ExportCommittedResultOnce(*ExportSource,Id,ResultsRoot);});
    if (Decision == CommitDecision::Retry) return;
    ExportJob.Reset();
    if (Decision == CommitDecision::Accepted) State = StateType::Terminal;
    else
    {
        Store.LoadVerified({},ExportSource);
        Pause(TEXT("本轮结果已保存，独立结果文件待导出"),true);
    }
}
bool UExperimentRecoveryCoordinator::RetryExport()
{
    return !bBusy && State == StateType::ExportPaused && BeginExport();
}
bool UExperimentRecoveryCoordinator::RequestNewRun()
{
    if (bBusy || !CanBeginNewRun() || !BeginNextRun) return false;
    TOptional<FVerifiedCommittedCheckpoint> Head;
    if (Store.LoadVerified({},Head) != ECheckpointHistory::Verified || !Head || !Head->Get().IsTerminal() ||
        !CheckTerminalHistory(Head->Get())) return false;
    const auto ResetRun = BeginNextRun;
    ResetRun();
    return true;
}
bool UExperimentRecoveryCoordinator::RetryPreparedEnding(CommitEvidence Evidence)
{
    if (ConfirmedEnding && (Evidence!=CommitEvidence::Committed || !CheckTerminalHistory(*PendingEnding))) return false;
    if (Evidence == CommitEvidence::Committed)
    {
        // A fresh head read may confirm this ending for export. No further publish is allowed.
        ConfirmedEnding=PendingEnding;
        CommitJob.Reset();
    }
    else if (Evidence == CommitEvidence::NotCommitted && CurrentPurpose == Purpose::TechnicalTermination)
    {
        // An explicit operator action may open a new commit, never replenish
        // the exhausted one. Preserve the decision, result ID and frozen cut.
        FCheckpointEnvelope Cut;
        if (!FExperimentSnapshotCodec::DecodeAndValidate(PendingEnding->GetPayload(),Cut) ||
            !Cut.Session.state.technicallyEndedAt || Cut.CommitId!=PendingCommit) return false;
        Cut.CommitId=FGuid::NewGuid();
        Cut.Diagnostics=Diagnostics;
        TArray<uint8> Bytes;
        if (!Cut.CommitId.IsValid() || Cut.CommitId==PendingCommit || !FExperimentSnapshotCodec::BuildResultRecord(Cut) ||
            !FExperimentSnapshotCodec::EncodeBundle(Cut,Bytes) || Bytes.Num()>Config->MaxBundleBytes) return false;
        auto Next=Store.Prepare(MoveTemp(Bytes),true,PendingEnding->GetRecoverySource(),Cut.CommitId);
        if (!Next || Next->GetParent()!=PendingEnding->GetParent() || Next->GetSerial()!=PendingEnding->GetSerial()) return false;
        PendingCommit=Cut.CommitId;
        PendingEnding=MakeShared<FExperimentStoredCheckpoint>(MoveTemp(*Next));
        CommitJob=MakeUnique<FCommitJob>(CurrentPurpose,PendingEnding.ToSharedRef());
    }
    else return false;
    State = StateType::Commit;
    return true;
}
bool UExperimentRecoveryCoordinator::RequestTechnicalEnd()
{
    if (bBusy || bRequestedRecovery || State != StateType::RecoveryPaused || !EndAffectedRun || !World.IsValid() || bTerminal) return false;
    if (PendingEnding)
    {
        const auto Evidence = Store.ProbeCommit(*PendingEnding);
        if (ConfirmedEnding.IsValid() || Evidence != CommitEvidence::NotCommitted || CurrentPurpose == Purpose::TechnicalTermination)
            return RetryPreparedEnding(Evidence);
    }
    if (ConfirmedEnding.IsValid()) return false;
    TOptional<FVerifiedCommittedCheckpoint> Head;
    const auto History = Store.LoadVerified({},Head);
    if ((History != ECheckpointHistory::Verified && History != ECheckpointHistory::Empty) ||
        (Head && Head->Get().IsTerminal())) return false;
    if (bLoadedFromDisk || (RestoreSource && !bReadyForContinuation))
    {
        // A newly bound Session may still hold its default Preparing state.
        // Finish loading the selected source before sealing the requested ending.
        if (!Head) return false;
        if (bSessionInstalled) State = StateType::Restore;
        else
        {
            FCheckpointEnvelope Verified;
            if (!FExperimentSnapshotCodec::DecodeVerified(*Head,Verified)) return false;
            bRequestedRecovery = true;
        }
        bTechnicalEndPending = true;
        return true;
    }
    const auto View=Session.IsValid() ? Session->View() : TOptional<ExperimentViewProjection>{};
    const bool PendingTechnical=CurrentPurpose==Purpose::TechnicalTermination && View &&
        View->phase==ExperimentPhase::Ended;
    if (!PendingTechnical && !EndAffectedRun()) return false;
    World->ReleaseFreeze(true); World->FinishRestore(); CommitJob.Reset();
    StartCapture(Purpose::TechnicalTermination);
    return true;
}
void UExperimentRecoveryCoordinator::CancelForWorld()
{
    if (World.IsValid()) { World->ReleaseFreeze(true); World->FinishRestore(); }
    Store.ReleaseRunLease();
    State = StateType::Detached;
    CommitJob.Reset(); PendingEnding.Reset(); ExportJob.Reset(); ExportSource.Reset(); RestoreSource.Reset(); CaptureBarrier.Reset(); Incident.Reset();
    Session.Reset(); Director.Reset(); World.Reset(); Config = nullptr; Writer = nullptr;
    bBaseline = bTerminal = bLoadedFromDisk = bRequestedRecovery = bSessionInstalled = bReadyForContinuation = false;
    bContinuationCommitted = false;
    bTechnicalEndPending = false;
    Sequence = Run = 0; LastCommit.Invalidate(); PendingCommit.Invalidate(); LatestRecoverySource.Invalidate();
    ConfirmedEnding.Reset();
    Diagnostics.Reset(); LastDiagnostic.Reset(); Ledger = {}; LastPhase = ExperimentPhase::Preparing;
    ActivateVerifiedCut = {}; ResumeNormalWorldClock = {}; BeginNextRun = {}; EndAffectedRun = {};
}
