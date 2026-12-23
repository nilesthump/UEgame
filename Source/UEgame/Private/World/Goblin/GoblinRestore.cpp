#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Components/CapsuleComponent.h"

using namespace experiment::checkpoint;

void FGoblinCheckpointParticipant::BeginBinding(FSphericalMotionKey Key)
{
    Source=Key;
    ConfigRevision=Encounter.Revision;
    SphereCenter=FSphericalDataMapper::Centimeters(Encounter.Spatial->GetResolvedFrame()->centerMeters);
    Windup=Encounter.Data->PunchWindupSeconds;
    PunchDuration=Windup+Encounter.Data->PunchActiveSeconds+Encounter.Data->PunchRecoverySeconds;
    // The Director keeps this component while replacing the actors. A
    // staged restore survives its own rebind, never the following run.
    if (Target && !ReadySerial && Target->run==Key.Run &&
        Target->recoveryGeneration==Key.RecoveryGeneration) return;
    Frozen.reset();
    Target.reset();
    Installed.reset();
    ReadySerial=0;
}

StepResult FGoblinCheckpointParticipant::CancelAndDrain(const RestoreKey& K)
{
    if (Target==K) return StepResult::Done;
    if (!IsInGameThread() || Frozen || !K.run || K.run!=Source.Run || !K.sourceCaptureId ||
        !K.restoreId || !K.continuationId || K.recoveryGeneration<=Source.RecoveryGeneration ||
        (Target && K.recoveryGeneration<=Target->recoveryGeneration)) return StepResult::Fault;
    if (Encounter.bDeciding || (Encounter.CombatWorld.IsValid() && Encounter.CombatWorld->IsAdvancingCombat()))
        return StepResult::Deferred;
    Encounter.bFrozen=true;
    for (const auto& Agent:Encounter.Goblins)
        if (Agent.IsValid()) Agent->Behavior->Retire();
    Target=K;
    ReadySerial=0;
    Installed.reset();
    return StepResult::Done;
}

StepResult FGoblinCheckpointParticipant::RestoreCheckpointValue(const FGoblinCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K)
{
    if (Target!=K || !ValidateCheckpointValue(V,M,K)) return StepResult::Fault;
    if (Installed)
    {
        TArray<uint8> Before,After;
        return FGoblinCheckpointValue::Encode(*Installed,Before) && FGoblinCheckpointValue::Encode(V,After) &&
            Before==After ? StepResult::Done : StepResult::Fault;
    }
    Installed=V;
    return StepResult::Done;
}

StepResult FGoblinCheckpointParticipant::RebuildBindings(const RestoreKey& K)
{
    if (Target!=K || !Installed) return StepResult::Fault;
    if (ReadySerial) return CaptureReadiness(K) ? StepResult::Done : StepResult::Fault;
    if (!Encounter.IsReady() || Encounter.PlayerKey.RecoveryGeneration!=K.recoveryGeneration) return StepResult::Deferred;
    const auto& V=*Installed;
    if (V.ConfigRevision!=Encounter.Revision || V.SpatialRevision!=Encounter.PlayerKey.SpatialRevision ||
        Encounter.bStarted || Encounter.CombatWorld->IsAdvancingCombat()) return StepResult::Fault;
    auto Actors=Encounter.GetGoblins();
    Actors.Insert(Encounter.GetChild(),0);
    // Place every capsule first. Combat then snapshots these poses as both
    // ends of the new generation's first interval. No old path is replayed.
    for (int32 I=0;I<Actors.Num();++I)
    {
        const auto& Item=V.Members[I];
        auto* Move=CastChecked<USphericalCharacterMovementComponent>(Actors[I]->GetCharacterMovement());
        const auto Key=Move->GetMotionKey();
        if (Key.Entity!=Item.Entity || Key.RecoveryGeneration!=K.recoveryGeneration) return StepResult::Fault;
        Move->SetGravityDirection(-Item.Rotation.GetUpVector());
        Actors[I]->SetActorLocationAndRotation(Item.Location,Item.Rotation,false,nullptr,ETeleportType::TeleportPhysics);
        if (!Actors[I]->GetActorLocation().Equals(Item.Location,.001) ||
            !Actors[I]->GetActorQuat().Equals(Item.Rotation,.0001)) return StepResult::Fault;
    }
    for (int32 I=0;I<Actors.Num();++I)
    {
        const auto& Item=V.Members[I];
        auto* Move=CastChecked<USphericalCharacterMovementComponent>(Actors[I]->GetCharacterMovement());
        Move->SetMovementMode(EMovementMode(Item.Movement));
        if (Item.Movement==MOVE_Walking)
        {
            Move->FindFloor(Item.Location,Move->CurrentFloor,false);
            if (!Move->CurrentFloor.IsWalkableFloor()) return StepResult::Fault;
            Move->SetBaseFromFloor(Move->CurrentFloor);
        }
        Move->Velocity=Item.Velocity;
        Move->PendingLaunchVelocity=Item.PendingLaunch;
        Move->PendingImpulseToApply=Item.PendingImpulse;
        Move->PendingForceToApply=Item.PendingForce;
        Move->UpdateComponentVelocity();
        auto* Agent=Cast<AGoblinCharacter>(Actors[I]);
        if (!Agent) continue;
        auto* AI=Agent->Behavior.Get();
        AI->Cursor=Item.Behavior;
        AI->LastMap=AI->Cursor.Pickup.obstacleRevision;
        if (const auto* Restored=Encounter.Nav->GetRestoredGoal(Item.Entity))
            if (Restored->Generation!=1 || Restored->GoalRevision>AI->Cursor.GoalRevision) return StepResult::Fault;
        auto& Punch=Agent->Punch->Runtime;
        Punch=Item.Punch;
        if (Punch)
        {
            Punch->Action.source=FCombatDataMapper::ToCore(Move->GetMotionKey());
            for (auto& Hit:Punch->Damaged)
                Hit=FCombatDataMapper::ToCore(Hit.entity==1 ? Encounter.PlayerKey : Encounter.Child->Life->GetBinding());
        }
    }
    Encounter.Cursor=V.Target;
    Encounter.bStarted=V.bStarted;
    Encounter.bFrozen=false;
    ReadySerial=Encounter.PlayerKey.BindingRevision;
    return CaptureReadiness(K) ? StepResult::Done : StepResult::Fault;
}

std::optional<ReadinessProof> FGoblinCheckpointParticipant::CaptureReadiness(const RestoreKey& K) const
{
    if (!Installed || Target!=K || !ReadySerial || !Encounter.IsReady() || Encounter.PlayerKey.Run!=K.run ||
        Encounter.PlayerKey.RecoveryGeneration!=K.recoveryGeneration ||
        Encounter.PlayerKey.BindingRevision!=ReadySerial ||
        (Encounter.bFrozen && (!Frozen || Frozen->run!=K.run || Frozen->recoveryGeneration!=K.recoveryGeneration ||
            !Encounter.Spatial->GetCheckpointParticipant().IsCaptureFrozen()))) return {};
    auto Actors=Encounter.GetGoblins();
    Actors.Insert(Encounter.GetChild(),0);
    for (int32 I=0;I<Actors.Num();++I)
    {
        const auto* Move=CastChecked<USphericalCharacterMovementComponent>(Actors[I]->GetCharacterMovement());
        if (Move->GetMotionKey().Entity!=Installed->Members[I].Entity ||
            Move->GetMotionKey().RecoveryGeneration!=K.recoveryGeneration ||
            Move->UpdatedComponent!=Actors[I]->GetCapsuleComponent() ||
            !Actors[I]->GetCapsuleComponent()->IsQueryCollisionEnabled()) return {};
    }
    return ReadinessProof{K,GetVersion(),ReadySerial,true};
}
