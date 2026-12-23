#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

using namespace experiment::checkpoint;

DomainVersion FGoblinCheckpointParticipant::GetVersion() const
{
    return {Domain::Encounter,1,ConfigRevision,1};
}

namespace
{
constexpr uint64 EncounterInventory[]={2,3,4,5,6,7,21,22,23,24,25};
EntityVersion EncounterEntity(uint64 Id) { return {Id,1,EntityState::Present,true}; }
}

bool FGoblinCheckpointParticipant::AppendInventory(experiment::ExperimentPhase Phase,
    const FCheckpointEnvelope* Saved,FCheckpointWorldInventory& Out) const
{
    if (!Source.Run || !ConfigRevision || (!Saved && !Encounter.IsReady())) return false;
    if (Saved)
    {
        const auto* AI=Saved->Domains.FindByPredicate([](const auto& D){return D.Version.domain==Domain::Encounter;});
        const auto* Fight=Saved->Domains.FindByPredicate([](const auto& D){return D.Version.domain==Domain::Combat;});
        if (!AI || !Fight || Saved->Session.state.phase!=Phase || Phase==experiment::ExperimentPhase::Revisit ||
            AI->Version!=GetVersion() || Saved->SpatialRevision!=Source.SpatialRevision ||
            Saved->Barrier.run!=Source.Run) return false;
        const auto State=FGoblinCheckpointValue::Decode(AI->Data);
        const auto Combat=FCombatCheckpointValue::Decode(Fight->Data);
        if (!State || !Combat || Combat->Members.Num()!=7 || State->Run!=Source.Run || Combat->Run!=Source.Run ||
            State->SpatialRevision!=Source.SpatialRevision || State->ConfigRevision!=ConfigRevision ||
            State->Capture!=Saved->Barrier.captureId || State->Generation!=Saved->Barrier.recoveryGeneration ||
            Combat->Capture!=State->Capture || Combat->Generation!=State->Generation ||
            Combat->bClosed!=(Phase==experiment::ExperimentPhase::TimeSkip) ||
            State->Target.lastDirected>Combat->Members[0].LastAction) return false;
        // Combat owns all action IDs. A restored fist cannot mint a new
        // action, wield a dropped club simultaneously, or revive its owner.
        for (int32 I=1;I<State->Members.Num();++I)
        {
            const auto& SavedActor=State->Members[I];
            const auto& Actor=Combat->Members[I+1];
            if (SavedActor.Entity!=Actor.Life.State.key.entity || Actor.Weapon.Entity!=SavedActor.Entity+18 ||
                (SavedActor.Behavior.Pickup.mode!=experiment::PickupMode::Held && !Actor.Weapon.bDropped)) return false;
            if (!SavedActor.Punch) continue;
            const auto& Punch=*SavedActor.Punch;
            if (Actor.Life.State.health<=0 || !Actor.Weapon.bDropped || Actor.Weapon.Swing ||
                Actor.LastAction!=Punch.Action.serial || Punch.Action.source!=Actor.Life.State.key) return false;
            for (const auto& Hit:Punch.Damaged)
                if (Hit!=Combat->Members[0].Life.State.key && Hit!=Combat->Members[1].Life.State.key) return false;
        }
    }
    Out.Domains.Add(GetVersion());
    for (const auto Id:EncounterInventory) Out.Entities.Add(EncounterEntity(Id));
    return true;
}

StepResult FGoblinCheckpointParticipant::FreezeForCapture(const CaptureBarrier& B,FreezeProof& P)
{
    const auto K=Encounter.PlayerKey;
    if (!IsInGameThread() || !Encounter.IsReady() || B.run!=K.Run || B.recoveryGeneration!=K.RecoveryGeneration ||
        !B.captureId || !B.freezeToken || !FMath::IsFinite(B.logicalWorldSeconds) || B.logicalWorldSeconds<0 ||
        !Encounter.Spatial->GetCheckpointParticipant().IsCaptureFrozen()) return StepResult::Fault;
    if ((Frozen && *Frozen!=B) || Encounter.bDeciding || Encounter.CombatWorld->IsAdvancingCombat())
        return StepResult::Deferred;
    Encounter.bFrozen=true;
    Frozen=B;
    P={B,GetVersion(),true,true,true};
    return StepResult::Done;
}

std::optional<FGoblinCheckpointValue> FGoblinCheckpointParticipant::CaptureCheckpointValue(
    const CheckpointManifest& M,const FreezeProof& P) const
{
    if (!Encounter.bFrozen || Frozen!=M.barrier || !Encounter.IsReady() ||
        !Encounter.Spatial->GetCheckpointParticipant().IsCaptureFrozen() || !CanCapture(M,P,GetVersion())) return {};
    FGoblinCheckpointValue V;
    V.Run=Frozen->run;
    V.Generation=Frozen->recoveryGeneration;
    V.Capture=Frozen->captureId;
    V.SpatialRevision=Encounter.PlayerKey.SpatialRevision;
    V.ConfigRevision=Encounter.Revision;
    V.LogicalSeconds=Frozen->logicalWorldSeconds;
    V.Target=Encounter.Cursor;
    V.bStarted=Encounter.bStarted;
    auto Actors=Encounter.GetGoblins();
    Actors.Insert(Encounter.GetChild(),0);
    for (const auto* Person:Actors)
    {
        auto& Item=V.Members.Emplace_GetRef();
        const auto* Move=CastChecked<USphericalCharacterMovementComponent>(Person->GetCharacterMovement());
        Item.Entity=Move->GetMotionKey().Entity;
        Item.Location=Person->GetActorLocation();
        Item.Rotation=Person->GetActorQuat();
        Item.Velocity=Move->Velocity;
        Item.PendingLaunch=Move->PendingLaunchVelocity;
        Item.PendingImpulse=Move->PendingImpulseToApply;
        Item.PendingForce=Move->PendingForceToApply;
        Item.Movement=uint8(Move->MovementMode.GetValue());
        if (const auto* Agent=Cast<AGoblinCharacter>(Person))
        {
            Item.Behavior=Agent->Behavior->State();
            Item.Punch=Agent->Punch->Runtime;
        }
    }
    if (!Validate(V,M)) return {};
    return V;
}

void FGoblinCheckpointParticipant::ReleaseFreeze(const CaptureBarrier& B) noexcept
{
    if (Frozen!=B) return;
    Frozen.reset();
    Encounter.bFrozen=false;
}

bool FGoblinCheckpointParticipant::Validate(const FGoblinCheckpointValue& V,const CheckpointManifest& M) const
{
    using namespace experiment;
    if ((Encounter.Data && (!Encounter.Data->ValidateValues() || uint64(Encounter.Data->Revision)!=ConfigRevision)) ||
        !V.Run || V.Run!=M.barrier.run || V.Run!=Source.Run ||
        V.Generation!=M.barrier.recoveryGeneration || !V.Capture || V.Capture!=M.barrier.captureId ||
        V.LogicalSeconds!=M.barrier.logicalWorldSeconds || !FMath::IsFinite(V.LogicalSeconds) || V.LogicalSeconds<0 ||
        V.SpatialRevision!=M.spatialRevision || V.SpatialRevision!=Source.SpatialRevision ||
        V.ConfigRevision!=ConfigRevision || V.Members.Num()!=6 || V.Target.target>EncounterTarget::None ||
        !V.Target.revision || V.Target.revision==MAX_uint64 ||
        (V.Target.target==EncounterTarget::Player && !V.Target.lastDirected) ||
        std::count(M.versions.begin(),M.versions.end(),GetVersion())!=1 ||
        std::count_if(M.versions.begin(),M.versions.end(),[](const auto& D){return D.domain==Domain::Encounter;})!=1)
        return false;
    for (const auto Id:EncounterInventory)
        if (std::count(M.entities.begin(),M.entities.end(),EncounterEntity(Id))!=1 ||
            std::count_if(M.entities.begin(),M.entities.end(),[Id](const auto& E){return E.entity==Id;})!=1) return false;
    uint64 Id=2;
    for (const auto& Item:V.Members)
    {
        const auto& Behavior=Item.Behavior;
        const auto& Pickup=Behavior.Pickup;
        const FVector Up=(Item.Location-SphereCenter).GetSafeNormal();
        if (Item.Entity!=Id++ || Item.Location.ContainsNaN() || Item.Velocity.ContainsNaN() ||
            Item.PendingLaunch.ContainsNaN() || Item.PendingImpulse.ContainsNaN() || Item.PendingForce.ContainsNaN() ||
            Item.Rotation.ContainsNaN() || !Item.Rotation.IsNormalized() || Up.Dot(Item.Rotation.GetUpVector())<.99 ||
            (Item.Movement!=MOVE_Walking && Item.Movement!=MOVE_Falling) || Behavior.GoalRevision==MAX_uint64 ||
            !FMath::IsFinite(Behavior.Cadence.eligibleAt) || Behavior.Cadence.eligibleAt<0 ||
            Pickup.mode>PickupMode::Unarmed || !FMath::IsFinite(Pickup.bestMeters) || Pickup.bestMeters<0 ||
            !FMath::IsFinite(Pickup.progressAt) || Pickup.progressAt<0 || Pickup.progressAt>V.LogicalSeconds ||
            !FMath::IsFinite(Pickup.retryAt) || Pickup.retryAt<0 || Pickup.attempt==MAX_uint64 ||
            (Pickup.mode!=PickupMode::Held && (!Pickup.attempt || !Pickup.obstacleRevision)) ||
            (Pickup.mode==PickupMode::Unarmed && Pickup.retryAt<=Pickup.progressAt) ||
            (Item.Entity==2 && (Item.Punch || Behavior.GoalRevision || Behavior.Cadence!=GoblinCadence{} ||
                Pickup!=GoblinPickupCursor{}))) return false;
        if (!Item.Punch) continue;
        const auto& Punch=*Item.Punch;
        if (!Punch.Action.serial || Punch.Action.source.run!=V.Run || Punch.Action.source.entity!=Item.Entity ||
            !Punch.Action.source.generation || Pickup.mode!=PickupMode::Unarmed || !Punch.TargetRevision ||
            Punch.TargetRevision>V.Target.revision || Punch.Aim.ContainsNaN() || !Punch.Aim.IsNormalized() ||
            !FMath::IsFinite(Punch.Elapsed) || Punch.Elapsed<0 ||
            Punch.Elapsed>=PunchDuration ||
            (Punch.Elapsed<Windup && (Punch.TargetRevision!=V.Target.revision ||
                !Punch.Damaged.empty())) || Punch.Damaged.size()>2) return false;
        for (const auto& Hit:Punch.Damaged)
            if (Hit.run!=V.Run || !Hit.generation || (Hit.entity!=1 && Hit.entity!=2) ||
                std::count(Punch.Damaged.begin(),Punch.Damaged.end(),Hit)!=1) return false;
    }
    return true;
}

bool FGoblinCheckpointParticipant::ValidateCheckpointValue(const FGoblinCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K) const
{
    return K.run==V.Run && K.sourceCaptureId==V.Capture && K.restoreId && K.continuationId &&
        K.recoveryGeneration>V.Generation && (Target==K || K.recoveryGeneration>Source.RecoveryGeneration) &&
        Validate(V,M);
}
