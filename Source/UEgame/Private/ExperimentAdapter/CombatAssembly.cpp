#include "ExperimentAdapter/CombatAssembly.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Goblin/EncounterBehaviorComponent.h"

bool AExperimentWorldDirector::BindRescueCombat(FCombatWorldBindings In)
{
    check(IsInGameThread());
    auto* Hero=PlayerCharacter.Get();
    auto* Root=GetSpatialRoot();
    auto* Data=CombatConfig.LoadSynchronous();
    if (!Hero || !Root || !Data || !Adapter.IsValid() || !Adapter->IsCurrentBinding(this,BindingRun) ||
        !CombatWorld || !CombatWorld->IsRegistered() || CombatWorld->IsCombatReady()) return false;
    const auto Key=Hero->PlayerMovement()->GetMotionKey();
    const auto State=Adapter->View();
    using EPhase=experiment::ExperimentPhase;
    if (!State || Key.Run!=BindingRun || State->recoveryGeneration!=Key.RecoveryGeneration ||
        (In.bRevisit ? (State->phase!=EPhase::TimeSkip && State->phase!=EPhase::Revisit) :
            (State->phase!=EPhase::Preparing && State->phase!=EPhase::Rescue && State->phase!=EPhase::TimeSkip)))
        return false;
    const TWeakObjectPtr<AExperimentWorldDirector> BoundWorld(this);
    const auto Host=Adapter;
    const auto Player=PlayerCharacter;
    auto Current=[BoundWorld,Host,Player,Key]()
    {
        return BoundWorld.IsValid() && Host.IsValid() && Host->IsCurrentBinding(BoundWorld.Get(),Key.Run) &&
            Player.IsValid() && Player->PlayerMovement()->GetMotionKey()==Key;
    };
    In.PlayerKey=Key;
    const bool bTown=In.bRevisit;
    In.Gameplay=[Current,Host,Key,bTown]()
    {
        if (!Current() || !Host->AllowsGameplay()) return false;
        const auto View=Host->View();
        return View && View->phase==(bTown ? EPhase::Revisit : EPhase::Rescue) &&
            View->recoveryGeneration==Key.RecoveryGeneration;
    };
    In.IsRescueClosed=[Current,Host,bTown]()
    {
        const auto View=Current() ? Host->View() : TOptional<experiment::ExperimentViewProjection>{};
        return !bTown && View && View->phase==EPhase::TimeSkip;
    };
    In.Clock=[Current,Host]()->std::optional<experiment::ExperimentMoment>
    {
        if (!Current()) return {};
        return Host->SampleBranchClock();
    };
    In.CommitBatch=[Current,Host,BoundWorld](const FCombatBatch& Batch)
    {
        return Current() && Host->CommitCombatBatch(BoundWorld.Get(),Batch);
    };
    In.IsIntentCurrent=[Current,Player,Key](const FPlayerAttackIntent& Intent)
    {
        if (!Current() || !Player->CanPlay() || Intent.Aim.Binding!=Key) return false;
        const auto* PC=Cast<AExperimentPlayerController>(Player->GetController());
        if (!PC || !PC->HasGameplayControl() || PC->GetPawn()!=Player.Get()) return false;
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        if (!Camera || !Camera->GetFinalAim()) return false;
        const auto& Aim=*Camera->GetFinalAim();
        return Aim.Binding==Key && Aim.GameFrame==GFrameCounter && Intent.Aim.GameFrame==Aim.GameFrame &&
            Intent.Aim.ViewRevision==Aim.ViewRevision && Intent.Aim.ViewSerial==Aim.ViewSerial &&
            Intent.Aim.Origin==Aim.Origin && Intent.Aim.Direction==Aim.Direction;
    };
    if (UsesEncounter() && !bTown) Encounter->BindClock(In.Gameplay,In.Clock);
    return CombatWorld->BindRun(*Hero,*Root,*Data,MoveTemp(In)) &&
        (bTown || !UsesEncounter() || Encounter->ConnectCombat(*CombatWorld));
}

bool UExperimentSubsystem::DiscoverThreat(AExperimentWorldDirector* Director,experiment::RunId Run,uint64 Generation)
{
    check(IsInGameThread());
    // Only a perception observation outside the step can start discovery.
    // OnDirected runs before the action batch reaches Session.
    if (!IsCurrentBinding(Director,Run) || !AllowsGameplay() || Generation!=Session->RecoveryGeneration() ||
        (Director->GetCombatWorld() && Director->GetCombatWorld()->IsAdvancingCombat()) ||
        Session->View().phase!=experiment::ExperimentPhase::Rescue || Session->View().threatDiscoveredAt ||
        !NextSequence || NextSequence==MAX_uint64) return false;
    return Session->NotifyThreatDiscovered({NextContext(Run)});
}

bool UExperimentSubsystem::CommitCombatBatch(AExperimentWorldDirector* Director,const FCombatBatch& Batch)
{
    using namespace experiment;
    check(IsInGameThread());
    const auto& Snapshot=Batch.Encounter;
    if (!IsCurrentBinding(Director,Snapshot.runId) || !AllowsGameplay() ||
        !Director->GetCombatWorld() || !Director->GetCombatWorld()->IsCombatReady() ||
        !Director->GetCombatWorld()->IsAdvancingCombat()) return false;
    const auto Now=SampleBranchClock();
    if (!Now) return false;
    const auto Result=ApplyCombatFacts(*Session,NextSequence,Batch,*Now);
    if (!Result.accepted) return false;
    for (const auto& Effect : Result.commands)
        if (!DispatchWorldEffect(Director,Effect)) return false;
    return true;
}

experiment::ExperimentStepEffects ApplyCombatFacts(experiment::ExperimentSession& Session,
    uint64& NextSequence,const FCombatBatch& Batch,experiment::ExperimentMoment Now)
{
    using namespace experiment;
    const auto& Snapshot=Batch.Encounter;
    if (!Snapshot.valid || Snapshot.recoveryGeneration!=Session.RecoveryGeneration() ||
        Session.View().phase!=ExperimentPhase::Rescue || !Snapshot.batchId || Snapshot.batchId==MAX_uint64 ||
        !NextSequence || MAX_uint64-NextSequence<2*uint64(Batch.Executions.Num())+1) return {};

    if (Batch.Executions.IsEmpty())
        if (const auto Decision=Session.TryAdvanceQuietBatch(Snapshot,Now)) return {true,*Decision,{}};

    // Most frames have no new actions. Only stage a transaction when a malformed
    // later fact could otherwise leave a partially registered action in Session.
    std::optional<ExperimentSession> Pending;
    if (!Batch.Executions.IsEmpty()) Pending.emplace(Session);
    auto& Target=Pending ? *Pending : Session;
    uint64 Sequence=NextSequence;
    auto Context=[&](ExperimentMoment At)
    {
        return FactContext{Snapshot.runId,Sequence++,At,Snapshot.recoveryGeneration};
    };
    for (const auto& Action : Batch.Executions)
    {
        if (!Target.NotifyActionUsed({Context(Action.Occurred),Action.Action,Action.Kind})) return {};
        if (Action.bDirected && !Target.NotifyAttackAtGoblin({Context(Action.Occurred),Action.Action})) return {};
    }
    auto Result=Target.NotifyBatchSettled({Context(Now),Snapshot.batchId,true},Snapshot);
    if (!Result.accepted) return {};
    if (Pending) Session=MoveTemp(*Pending);
    NextSequence=Sequence;
    return Result;
}
