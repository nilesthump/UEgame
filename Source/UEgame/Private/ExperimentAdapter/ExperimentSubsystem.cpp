#include "ExperimentSubsystem.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "Audio/RevisitVoiceComponent.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Engine/LocalPlayer.h"
#include "ExperimentWorldDirector.h"
#include "BootstrapMarker.h"
#include "BootstrapPlayerController.h"
#include "BootstrapGameMode.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "World/Spherical/SphericalMinimapComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Persistence/ExperimentCheckpointStore.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Persistence/ExperimentSnapshotCodec.h"

namespace
{
experiment::ExperimentMoment ReadProcessClock(const UWorld& World)
{
    return {World.GetTimeSeconds(), FPlatformTime::Seconds()};
}

bool ReadRestoreSource(const FExperimentCheckpointStore& Store, FGuid DesiredCommit,
    experiment::SessionRestoreKey Key, bool bAtUnpublishedEnd, FCheckpointEnvelope& Out)
{
    TOptional<FVerifiedCommittedCheckpoint> Verified;
    // At an unpublished ending only the durable head can authorize rollback.
    const auto Status = Store.LoadVerified(bAtUnpublishedEnd ? FGuid{} : DesiredCommit, Verified);
    return DesiredCommit.IsValid() && Status == ECheckpointHistory::Verified && Verified.IsSet() &&
        Verified->Get().GetCommitId() == DesiredCommit && (!bAtUnpublishedEnd || !Verified->Get().IsTerminal()) &&
        FExperimentSnapshotCodec::DecodeVerified(*Verified, Out) && Out.Session.source == Key.source &&
        Out.Session.latestFactSequence != MAX_uint64 && Out.Session.lastSettledBatch != MAX_uint64;
}
}

std::optional<experiment::ExperimentMoment> UExperimentSubsystem::SampleBranchClock() const
{
    if (!Session || !BoundDirector.IsValid() || !BoundDirector->GetWorld()) return std::nullopt;
    if (FrozenBranchClock) return FrozenBranchClock;
    return ClockMapping.Map(ReadProcessClock(*BoundDirector->GetWorld()));
}

bool UExperimentSubsystem::ApplyAudioSettingsIntent(const ULocalPlayer* Player, const FLocalAudioSettings& Requested)
{
    check(IsInGameThread());
    if (!Player || Player != GetGameInstance()->GetFirstGamePlayer() || !Requested.HasValidLevels() ||
        Requested.Revision != AudioSettings.Revision) return false;
    if (Requested.Master == AudioSettings.Master && Requested.Effects == AudioSettings.Effects &&
        Requested.Environment == AudioSettings.Environment && Requested.Voice == AudioSettings.Voice) return true;
    const bool bModeChanged = Requested.IsVoiceMuted() != AudioSettings.IsVoiceMuted();
    AudioSettings = Requested;
    ++AudioSettings.Revision;
    if (BoundDirector.IsValid()) BoundDirector->GetWorldAudio()->ApplyLocalLevels(AudioSettings);
    OnAudioSettingsChanged.Broadcast(AudioSettings, bModeChanged);
    return true;
}

experiment::RunId UExperimentSubsystem::BindWorld(AExperimentWorldDirector* Director)
{
    check(IsInGameThread());
    if (!CanBindWorld(Director)) return 0;
    if (Director->GetWorld()->GetAuthGameMode<ABootstrapGameMode>() &&
        !FParse::Param(FCommandLine::Get(), TEXT("B01RescueGraybox")) &&
        !FParse::Param(FCommandLine::Get(), TEXT("B01AftermathGraybox")))
        return BindPersistentWorld(Director, FPaths::ProjectSavedDir() / TEXT("Experiment/001"), 0);
    return FinishWorldBinding(Director, NextRunId++);
}
bool UExperimentSubsystem::CanBindWorld(const AExperimentWorldDirector* Director) const
{
    return IsValid(Director) && !Director->IsActorBeingDestroyed() && Director->GetWorld() &&
        Director->GetWorld()->IsGameWorld() && Director->GetWorld()->GetGameInstance() == GetGameInstance() &&
        Director->GetWorld() == GetGameInstance()->GetWorld() && !BoundDirector.IsValid() &&
        (!PendingRunSelection.IsValid() || PendingRunSelection.Get() == Director);
}
experiment::RunId UExperimentSubsystem::FinishWorldBinding(AExperimentWorldDirector* Director, experiment::RunId Run)
{
    if (Session) Session->InvalidatePendingEffects();
    Session = MakeUnique<experiment::ExperimentSession>(Run);
    PendingRunSelection.Reset();
    BoundDirector = Director;
    Director->Adapter = this;
    Director->BindingRun = Run;
    ClockMapping = {};
    FrozenBranchClock.reset();
    Director->CreateSpatialWorld();
    Director->BindWorldAudio(Session->View().runId, Session->RecoveryGeneration());
    if (auto* Root = Director->GetSpatialRoot()) Root->BindCheckpointRun(Session->View().runId, 0);
    BindPlayerPresentation(Cast<ABootstrapPlayerController>(Director->GetWorld()->GetFirstPlayerController()));
    NextSequence = 1; NextBatch = 1;
    return Session->View().runId;
}
void UExperimentSubsystem::BindPlayerPresentation(ABootstrapPlayerController* Player)
{
    if (IsValid(Player) && Player->IsLocalController() && Player->GetGameInstance() == GetGameInstance() &&
        BoundDirector.IsValid() && Player->GetWorld() == BoundDirector->GetWorld())
        Player->GetMinimap()->BindSpatial(BoundDirector->GetSpatialRoot(), this);
}
bool UExperimentSubsystem::IsCurrentBinding(const AExperimentWorldDirector* Director, experiment::RunId Run) const
{
    return IsValid(Director) && !Director->IsActorBeingDestroyed() && Director->GetWorld() &&
        BoundDirector.Get() == Director && Session &&
        Run != 0 && Session->View().runId == Run &&
        Director->GetWorld() == GetGameInstance()->GetWorld() &&
        Director->GetWorld()->GetGameInstance() == GetGameInstance();
}
void UExperimentSubsystem::UnbindWorld(AExperimentWorldDirector* Director)
{
    check(IsInGameThread());
    if (PendingRunSelection.Get() == Director) PendingRunSelection.Reset();
    if (BoundDirector.Get() != Director) return;
    ReleaseRecovery();
    // Unbinding can precede EndPlay while another run takes over the same viewport.
    if (IsValid(Director))
    {
        Director->ClearRecoveryPresentation();
        if (auto* Player = Cast<ABootstrapPlayerController>(Director->GetWorld()->GetFirstPlayerController()))
            Player->GetMinimap()->BindSpatial(nullptr, nullptr);
        Director->GetVoiceComponent()->ResetForBinding();
        Director->GetWorldAudio()->ResetForBinding();
        Director->ReleaseSpatialWorld();
        Director->RemoveTransitionCover();
        Director->RemoveTownDialogue();
    }
    if (Session) Session->InvalidatePendingEffects();
    BoundDirector.Reset();
}
bool UExperimentSubsystem::NotifyBootstrapReady(AExperimentWorldDirector* Director, experiment::RunId Run)
{
    return NotifyReadyForGeneration(Director, Run, 0);
}
bool UExperimentSubsystem::NotifyReadyForGeneration(AExperimentWorldDirector* Director, experiment::RunId Run, uint64 Generation)
{
    check(IsInGameThread());
    if (!IsCurrentBinding(Director, Run) || !Director->IsBootstrapAssembled() || !AllowsGameplay()) return false;
    const auto Now = SampleBranchClock();
    return Now && Session->NotifyWorldReady({Run, *Now, Generation});
}
TOptional<experiment::ExperimentViewProjection> UExperimentSubsystem::View() const
{
    if (!Session) return {};
    return Session->View();
}
std::optional<experiment::RescueMethod> UExperimentSubsystem::LockedRescueMethod(
    const AExperimentWorldDirector* Director, experiment::RunId Run) const
{
    if (!IsCurrentBinding(Director, Run)) return std::nullopt;
    const auto Outcome = Session->RescueOutcome();
    return Outcome && Outcome->succeeded ? Outcome->method : std::nullopt;
}
void UExperimentSubsystem::Deinitialize()
{
    ReleaseRecovery();
    if (BoundDirector.IsValid())
    {
        BoundDirector->ReleaseSpatialWorld();
        BoundDirector->GetVoiceComponent()->ResetForBinding();
        BoundDirector->GetWorldAudio()->ResetForBinding();
        BoundDirector->RemoveTransitionCover();
        BoundDirector->RemoveTownDialogue();
    }
    if (Session) Session->InvalidatePendingEffects();
    BoundDirector.Reset();
    Session.Reset();
    Super::Deinitialize();
}

std::optional<experiment::ExperimentSessionCheckpoint> UExperimentSubsystem::CaptureSession(
    const AExperimentWorldDirector* Director, experiment::SessionCaptureKey Key) const
{
    check(IsInGameThread());
    if (!IsCurrentBinding(Director, Key.run)) return std::nullopt;
    return Session->CaptureCheckpoint(Key);
}

bool UExperimentSubsystem::ValidateSessionRestore(const AExperimentWorldDirector* Director,
    const experiment::ExperimentSessionCheckpoint& Value, experiment::SessionRestoreKey Key) const
{
    check(IsInGameThread());
    return !Recovery && IsCurrentBinding(Director, Key.source.run) && Value.latestFactSequence != MAX_uint64 &&
        Value.lastSettledBatch != MAX_uint64 && Session->ValidateCheckpoint(Value, Key);
}

bool UExperimentSubsystem::InstallSessionRestore(const AExperimentWorldDirector* Director,
    const experiment::ExperimentSessionCheckpoint& Value, experiment::SessionRestoreKey Key)
{
    if (!ValidateSessionRestore(Director, Value, Key) || !Session->CommitCheckpointRestore(Value, Key)) return false;
    FinishRestoreInstall(Director, Value);
    return true;
}

bool UExperimentSubsystem::ValidateVerifiedSessionRestore(const AExperimentWorldDirector* Director,
    const FExperimentCheckpointStore& Store, FGuid DesiredCommit, experiment::SessionRestoreKey Key) const
{
    check(IsInGameThread());
    if (!IsCurrentBinding(Director, Key.source.run) || !Recovery || !Recovery->OwnsRunStore(Store)) return false;
    const bool bAtEnd = Session->View().phase == experiment::ExperimentPhase::Ended;
    FCheckpointEnvelope Source;
    if (!ReadRestoreSource(Store, DesiredCommit, Key, bAtEnd, Source)) return false;
    return bAtEnd ? Session->ValidateUnpublishedTerminalRecovery(Source.Session, Key)
                  : Session->ValidateCheckpoint(Source.Session, Key);
}

bool UExperimentSubsystem::InstallVerifiedSessionRestore(AExperimentWorldDirector* Director,
    const FExperimentCheckpointStore& Store, FGuid DesiredCommit, experiment::SessionRestoreKey Key)
{
    check(IsInGameThread());
    if (!IsCurrentBinding(Director, Key.source.run) || !Recovery || !Recovery->OwnsRunStore(Store)) return false;
    const bool bAtEnd = Session->View().phase == experiment::ExperimentPhase::Ended;
    FCheckpointEnvelope Source;
    if (!ReadRestoreSource(Store, DesiredCommit, Key, bAtEnd, Source)) return false;
    const bool bInstalled = bAtEnd ? Session->CommitUnpublishedTerminalRecovery(Source.Session, Key)
                                   : Session->CommitCheckpointRestore(Source.Session, Key);
    if (!bInstalled) return false;
    // A pre-town checkpoint has no Revisit participant to retire the town.
    // Remove its actors before navigation and collision rebuild the old era.
    if (Director->UsesEncounter() && !Source.Domains.ContainsByPredicate([](const auto& Part)
        { return Part.Version.domain == experiment::checkpoint::Domain::Revisit; }))
    {
        Director->GetNarrative()->ResetNarrative();
        Director->GetPresentation()->CancelPresentation();
        Director->GetRevisitLayout()->ResetLayout();
    }
    FrozenBranchClock = Source.BranchClock;
    FinishRestoreInstall(Director, Source.Session);
    return true;
}

void UExperimentSubsystem::FinishRestoreInstall(const AExperimentWorldDirector* Director,
    const experiment::ExperimentSessionCheckpoint& Value)
{
    if (!Recovery || Value.state.phase == experiment::ExperimentPhase::Ended)
    {
        Director->GetVoiceComponent()->ResetForBinding();
        Director->GetWorldAudio()->ResetForBinding();
    }
    NextSequence = FMath::Max<uint64>(NextSequence, Value.latestFactSequence + 1);
    NextBatch = FMath::Max<experiment::BatchId>(NextBatch, Value.lastSettledBatch + 1);
}

experiment::ExperimentStepEffects UExperimentSubsystem::ActivateSessionRestore(
    const AExperimentWorldDirector* Director, experiment::SessionRestoreKey CommittedAndReady)
{
    if (Recovery) return {};
    return ActivateInstalledCheckpoint(Director, CommittedAndReady);
}

experiment::ExperimentStepEffects UExperimentSubsystem::ActivateInstalledCheckpoint(
    const AExperimentWorldDirector* Director, experiment::SessionRestoreKey CommittedAndReady)
{
    check(IsInGameThread());
    if (!IsCurrentBinding(Director, CommittedAndReady.source.run)) return {};
    auto Result = Session->ActivateRecoveredCheckpoint(CommittedAndReady);
    if (Result.accepted && FrozenBranchClock)
    {
        ClockMapping = {ReadProcessClock(*Director->GetWorld()), *FrozenBranchClock};
        FrozenBranchClock.reset();
    }
    if (Result.accepted && !Recovery && BoundDirector.IsValid())
    {
        const auto LiveAudio = BoundDirector->GetWorldAudio()->GetCheckpointBinding();
        if (LiveAudio.Run != CommittedAndReady.source.run || LiveAudio.RecoveryGeneration != CommittedAndReady.generation)
            BoundDirector->BindWorldAudio(CommittedAndReady.source.run, CommittedAndReady.generation);
    }
    return Result;
}

experiment::ExperimentStepEffects UExperimentSubsystem::SubmitWorldReceipt(
    const AExperimentWorldDirector* Director, const experiment::WorldReceipt& Receipt)
{
    using namespace experiment;
    check(IsInGameThread());
    if (!Session || !IsCurrentBinding(Director, Session->View().runId) || !AllowsGameplay()) return {};
    return std::visit([&](const auto& Value) -> ExperimentStepEffects
    {
        using T = std::decay_t<decltype(Value)>;
        if constexpr (std::is_same_v<T, WorldReadyFact>)
            return {Director->IsBootstrapAssembled() && Session->NotifyWorldReady(Value), RescueDecision::Continue, {}};
        else if constexpr (std::is_same_v<T, ThreatDiscoveredFact>)
            return {Session->NotifyThreatDiscovered(Value), RescueDecision::Continue, {}};
        else if constexpr (std::is_same_v<T, ActionUsedFact>)
            return {Session->NotifyActionUsed(Value), RescueDecision::Continue, {}};
        else if constexpr (std::is_same_v<T, AttackDirectedAtGoblinFact>)
            return {Session->NotifyAttackAtGoblin(Value), RescueDecision::Continue, {}};
        else if constexpr (std::is_same_v<T, AftermathObservedFact>)
            return Session->NotifyAftermathObserved(Value);
        else if constexpr (std::is_same_v<T, StableEncounterReceipt>)
            return Session->NotifyBatchSettled(Value.settled, Value.encounter);
        else if constexpr (std::is_same_v<T, SkipReadyReceipt>)
            return Session->NotifySkipReady(Value.context, Value.token, Value.milestone);
        else if constexpr (std::is_same_v<T, ControlRestoredReceipt>)
            return {Session->NotifyControlRestored(Value.context, Value.token), RescueDecision::Continue, {}};
        else
            return Session->NotifyRevisitContentDelivered(Value.context, Value.content, Value.playbackGeneration, Value.delivery);
    }, Receipt);
}

bool UExperimentSubsystem::ConsumeWorldEffect(const AExperimentWorldDirector* Director,
    const experiment::ExperimentEffect& Effect)
{
    check(IsInGameThread());
    return IsCurrentBinding(Director, Effect.runId) && Session->TryConsumeEffect(Effect);
}

bool UExperimentSubsystem::DispatchWorldEffect(AExperimentWorldDirector* Director,
    const experiment::ExperimentEffect& Effect)
{
    return ConsumeWorldEffect(Director, Effect) && Director->ExecuteBootstrapEffect(Effect);
}

experiment::FactContext UExperimentSubsystem::NextContext(experiment::RunId Run)
{
    const auto Now = SampleBranchClock();
    if (!Now) return {};
    return {Run, NextSequence++, *Now, Session->RecoveryGeneration()};
}
bool UExperimentSubsystem::ObserveBootstrapAftermath(AExperimentWorldDirector* Director, experiment::RunId Run)
{
    check(IsInGameThread());
    if (!IsCurrentBinding(Director, Run) || !Director->HasObservableAftermath()) return false;
    const auto Effects = Session->NotifyAftermathObserved({NextContext(Run)});
    if (!Effects.accepted) return false;
    // Receipts retain occurrence context and drain only after the entire effect batch.
    struct SnapshotReceipt { experiment::SettlementCompletedFact Fact; experiment::EncounterSnapshot Snapshot; };
    TArray<SnapshotReceipt> Receipts;
    for (const auto& Effect : Effects.commands)
    {
        if (!IsCurrentBinding(Director, Run) || !Session->TryConsumeEffect(Effect)) return false;
        if (Effect.kind != experiment::EffectKind::RequestStableSnapshot) return false;
        const auto Batch = NextBatch++;
        const auto Snapshot = Director->SampleBootstrapEncounter(Run, Batch);
        if (!Snapshot.valid) return false;
        Receipts.Add({{NextContext(Run), Batch, true}, Snapshot});
    }
    for (const auto& Receipt : Receipts)
        if (!ApplySettlement(Director, Receipt.Fact, Receipt.Snapshot)) return false;
    return true;
}
bool UExperimentSubsystem::ApplySettlement(AExperimentWorldDirector* Director,
    const experiment::SettlementCompletedFact& Fact, const experiment::EncounterSnapshot& Snapshot)
{
    if (!IsCurrentBinding(Director, Fact.context.runId)) return false;
    const auto Settled = Session->NotifyBatchSettled(Fact, Snapshot);
    if (!Settled.accepted) return false;
    for (const auto& Effect : Settled.commands)
    {
        if (!DispatchWorldEffect(Director, Effect)) return false;
    }
    return true;
}
bool UExperimentSubsystem::AdvanceBootstrapRescue(AExperimentWorldDirector* Director, experiment::RunId Run,
    experiment::ActionKind Kind)
{
    check(IsInGameThread());
    if (!IsCurrentBinding(Director, Run) || Session->View().phase != experiment::ExperimentPhase::Rescue)
        return false;
    auto* Target = Director->NextRescueThreat();
    if (!Target) return false;
    if (!Session->View().threatDiscoveredAt)
        return Kind == experiment::ActionKind::Sword && Session->NotifyThreatDiscovered({NextContext(Run)});

    const auto Used = NextContext(Run);
    const experiment::ActionId Action = Used.sequence;
    if (!Session->NotifyActionUsed({Used, Action, Kind}) ||
        !Session->NotifyAttackAtGoblin({NextContext(Run), Action})) return false;
    Target->MarkDefeated();
    const auto Batch = NextBatch++;
    const auto Snapshot = Director->SampleBootstrapEncounter(Run, Batch);
    return ApplySettlement(Director, {NextContext(Run), Batch, true}, Snapshot);
}
bool UExperimentSubsystem::ReportTownContent(AExperimentWorldDirector* Director, experiment::RunId Run,
    experiment::RevisitContentId Id, uint64 Generation)
{
    if (!IsCurrentBinding(Director, Run)) return false;
    const auto Delivered = Session->NotifyRevisitContentDelivered(NextContext(Run), Id, Generation);
    for (const auto& Effect : Delivered.commands)
    {
        if (!DispatchWorldEffect(Director, Effect)) return false;
    }
    return Delivered.accepted;
}

bool UExperimentSubsystem::ReportSkipReady(AExperimentWorldDirector* Director, experiment::RunId Run,
    uint64 Token, experiment::SkipMilestone Milestone)
{
    if (!IsCurrentBinding(Director, Run)) return false;
    const auto Ready = Session->NotifySkipReady(NextContext(Run), Token, Milestone);
    for (const auto& Effect : Ready.commands)
    {
        if (!DispatchWorldEffect(Director, Effect)) return false;
    }
    return Ready.accepted;
}
bool UExperimentSubsystem::ReportControlRestored(AExperimentWorldDirector* Director, experiment::RunId Run, uint64 Token)
{
    return IsCurrentBinding(Director, Run) && Session->NotifyControlRestored(NextContext(Run), Token);
}
