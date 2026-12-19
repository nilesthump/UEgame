#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentProjectile.h"
#include "Combat/ExperimentWeapon.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Combat/CombatCheckpointParticipant.h"
#include <algorithm>

using namespace experiment::checkpoint;

DomainVersion FCombatCheckpointParticipant::GetVersion() const
{
    return {Domain::Combat,1,World.ConfigRevision,1};
}

StepResult FCombatCheckpointParticipant::FreezeForCapture(const CaptureBarrier& B,FreezeProof& P)
{
    const auto& K=World.Bindings.PlayerKey;
    if (!IsInGameThread() || !World.IsCombatReady() || B.run!=K.Run || B.recoveryGeneration!=K.RecoveryGeneration ||
        B.stableBatch!=World.Step || !B.captureId || !B.freezeToken || !FMath::IsFinite(B.logicalWorldSeconds) ||
        B.logicalWorldSeconds<0 || !World.Spatial->GetCheckpointParticipant().IsCaptureFrozen()) return StepResult::Fault;
    if ((Frozen && *Frozen!=B) || World.bProcessing || !World.Requests.IsEmpty() || !World.NpcRequests.IsEmpty())
        return StepResult::Deferred;
    for (const auto& M:World.Members)
        if (!M.bStory && M.Vital->PendingLanding) return StepResult::Deferred;
    World.bFrozen=true;
    Frozen=B;
    P={B,GetVersion(),true,true,true};
    return StepResult::Done;
}

std::optional<FCombatCheckpointValue> FCombatCheckpointParticipant::CaptureCheckpointValue(
    const CheckpointManifest& M,const FreezeProof& P) const
{
    if (!World.bFrozen || Frozen!=M.barrier || !World.IsCombatReady() ||
        !World.Spatial->GetCheckpointParticipant().IsCaptureFrozen() || !CanCapture(M,P,GetVersion())) return {};
    FCombatCheckpointValue V;
    V.Run=Frozen->run;
    V.Generation=Frozen->recoveryGeneration;
    V.Capture=Frozen->captureId;
    V.LogicalSeconds=Frozen->logicalWorldSeconds;
    V.Step=World.Step;
    V.SpatialRevision=World.Bindings.PlayerKey.SpatialRevision;
    V.ConfigRevision=World.ConfigRevision;
    V.Reserved=World.Reserved.Array();
    V.Reserved.Sort();
    for (const auto& Member:World.Members)
    {
        auto& Saved=V.Members.Emplace_GetRef();
        if (Member.bStory) Saved.Life.State={FCombatDataMapper::ToCore(Member.Key),
            experiment::CombatRole::StoryParticipant,1,1};
        else Saved.Life=Member.Vital->CaptureState();
        Saved.LastAction=Member.LastAction;
        if (Member.Weapon.IsValid()) Saved.Weapon=Member.Weapon->ReadWeapon();
    }
    for (const auto& Flight:World.Flights) V.Flights.Add(Flight->ReadFlight());
    if (!Validate(V,M)) return {};
    return V;
}

void FCombatCheckpointParticipant::ReleaseFreeze(const CaptureBarrier& B) noexcept
{
    if (Frozen!=B) return;
    World.bFrozen=false;
    Frozen.reset();
}

bool FCombatCheckpointParticipant::Validate(const FCombatCheckpointValue& V,const CheckpointManifest& M) const
{
    using namespace experiment;
    if (!World.Settings || !World.Settings->ValidateValues() || !V.Run || V.Run!=M.barrier.run ||
        V.Generation!=M.barrier.recoveryGeneration || !V.Capture || V.Capture!=M.barrier.captureId ||
        V.Step!=M.barrier.stableBatch || !FMath::IsFinite(V.LogicalSeconds) || V.LogicalSeconds<0 ||
        V.LogicalSeconds!=M.barrier.logicalWorldSeconds || V.SpatialRevision!=M.spatialRevision ||
        V.SpatialRevision!=World.Bindings.PlayerKey.SpatialRevision || V.ConfigRevision!=World.ConfigRevision ||
        V.Members.Num()!=World.Members.Num() || V.Members.Num()<7 ||
        std::count(M.versions.begin(),M.versions.end(),GetVersion())!=1 ||
        std::count_if(M.versions.begin(),M.versions.end(),[](const auto& D){return D.domain==Domain::Combat;})!=1)
        return false;
    const auto& Config=*World.Settings;
    TSet<uint64> Present;
    TSet<uint64> Actions;
    for (int32 I=0;I<V.Members.Num();++I)
    {
        const auto& Item=V.Members[I];
        const auto& Member=World.Members[I];
        const auto& Life=Item.Life;
        const auto& State=Life.State;
        const auto Role=Member.bStory ? CombatRole::StoryParticipant :
            (I==0 ? CombatRole::Player : (Member.Weapon.IsValid() ? CombatRole::Goblin : CombatRole::Child));
        const double Maximum=Role==CombatRole::Player ? Config.PlayerHealth :
            (Role==CombatRole::Child ? Config.ChildHealth : Config.GoblinHealth);
        if (State.key.run!=V.Run || State.key.entity!=Member.Key.Entity || !State.key.generation ||
            Present.Contains(State.key.entity) || State.role!=Role || !State.revision ||
            !FMath::IsFinite(State.health) || State.health<0 || State.health>Maximum ||
            !FMath::IsFinite(Life.StaggerUntil) || Life.StaggerUntil<0 || Life.ConsumedLaunch>Life.LaunchSerial ||
            (Role!=CombatRole::Goblin && Life.LaunchSerial) || (I!=0 && Life.StaggerUntil!=0)) return false;
        Present.Add(State.key.entity);
        const auto& W=Item.Weapon;
        if (!Member.Weapon.IsValid())
        {
            if (W.Entity || Item.LastAction) return false;
            continue;
        }
        if (!W.Entity || Present.Contains(W.Entity) || W.Entity!=Member.Weapon->ReadWeapon().Entity ||
            W.Bearer!=State.key || W.bClub!=(Role==CombatRole::Goblin) || (W.bDropped && (!W.bClub || W.Swing)) ||
            (W.bResting && (!W.bDropped || !W.DropVelocity.IsZero())) || W.DropVelocity.ContainsNaN() ||
            W.Segment.A.ContainsNaN() || W.Segment.B.ContainsNaN() ||
            W.Segment.Radius!=(W.bClub ? Config.ClubRadiusCm : Config.SwordRadiusCm) ||
            !FMath::IsNearlyEqual((W.Segment.B-W.Segment.A).Size(),W.bClub ? Config.ClubLengthCm : Config.SwordLengthCm,.001))
            return false;
        Present.Add(W.Entity);
        if (!W.Swing) continue;
        const auto& S=*W.Swing;
        if (!State.health || S.Action.source!=State.key || !S.Action.serial || S.Action.serial>Item.LastAction ||
            !S.Aim.IsNormalized() || !S.Axis.IsNormalized() || !FMath::IsFinite(S.Elapsed) || S.Elapsed<0 ||
            S.Elapsed>=(W.bClub ? Config.ClubWindupSeconds+Config.ClubSeconds+Config.ClubRecoverySeconds :
                Config.SwordSeconds) || (!W.bClub && S.TargetRevision) ||
            S.Cut.Action!=S.Action || !S.Cut.Revision ||
            S.Cut.LimitCm!=(W.bClub ? 0. : World.Bindings.Environment.CutLimitCm)) return false;
        if (I==0) Actions.Add(S.Action.serial);
        for (const auto& Key:S.Damaged)
            if (Key==State.key || std::count(S.Damaged.begin(),S.Damaged.end(),Key)!=1 ||
                !V.Members.ContainsByPredicate([&](const auto& Other){return Other.Life.State.key==Key;})) return false;
        for (const auto& E:S.Cut.Entries)
            if (!E.Lineage || !E.CutId || !FMath::IsFinite(E.UsedCm) || E.UsedCm<0 || E.UsedCm>S.Cut.LimitCm ||
                std::count_if(S.Cut.Entries.begin(),S.Cut.Entries.end(),[&](const auto& Other){
                    return E.Lineage==Other.Lineage && E.CutId==Other.CutId;
                })!=1) return false;
        if (S.Cut.LastCommitted && (S.Cut.LastCommitted->run!=V.Run || S.Cut.LastCommitted->stepSerial>V.Step ||
            S.Cut.LastCommitted->recoveryGeneration>V.Generation)) return false;
    }
    for (const auto& P:V.Flights)
    {
        if (P.bEnded || !P.Entity || Present.Contains(P.Entity) || P.Action.source!=V.Members[0].Life.State.key ||
            !P.Action.serial || P.Action.serial>V.Members[0].LastAction || Actions.Contains(P.Action.serial) ||
            P.SpatialRevision!=V.SpatialRevision || P.ConfigRevision!=V.ConfigRevision || P.Launch.frame!=World.Frame ||
            (P.Move!=CombatMove::Fireball && P.Move!=CombatMove::Rock) ||
            P.Launch.rangeMeters!=Config.ProjectileRangeMeters || P.Travelled>=P.Launch.rangeMeters ||
            !LatitudeTrajectory::SampleAtDistance(P.Launch,P.Travelled) ||
            !LatitudeTrajectory::SampleAtDistance(P.Launch,P.Launch.rangeMeters)) return false;
        Present.Add(P.Entity);
        Actions.Add(P.Action.serial);
    }
    uint64 Last=0;
    for (const auto Id:V.Reserved)
    {
        if (Id<=Last || std::count_if(M.entities.begin(),M.entities.end(),[&](const auto& E){return E.entity==Id;})!=1)
            return false;
        Last=Id;
        const bool bPresent=Present.Remove(Id)>0;
        const bool bInitial=World.Members.ContainsByPredicate([&](const auto& Actor){
            return Actor.Key.Entity==Id || (Actor.Weapon.IsValid() && Actor.Weapon->ReadWeapon().Entity==Id);
        });
        if (std::count(M.entities.begin(),M.entities.end(),EntityVersion{Id,1,
            bPresent ? EntityState::Present : EntityState::Retired,bInitial})!=1) return false;
    }
    return Present.IsEmpty();
}

bool FCombatCheckpointParticipant::ValidateCheckpointValue(const FCombatCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K) const
{
    return IsInGameThread() && K.run==World.Bindings.PlayerKey.Run && V.Run==K.run && M.barrier.run==K.run &&
        K.restoreId && K.continuationId &&
        K.sourceCaptureId==V.Capture && K.recoveryGeneration>V.Generation &&
        (Target==K || K.recoveryGeneration>World.Bindings.PlayerKey.RecoveryGeneration) && Validate(V,M);
}

StepResult FCombatCheckpointParticipant::CancelAndDrain(const RestoreKey& K)
{
    if (Target==K) return StepResult::Done;
    if (!IsInGameThread() || Frozen || !K.run || K.run!=World.Bindings.PlayerKey.Run || !K.sourceCaptureId ||
        !K.restoreId || !K.continuationId || K.recoveryGeneration<=World.Bindings.PlayerKey.RecoveryGeneration ||
        (Target && K.recoveryGeneration<=Target->recoveryGeneration)) return StepResult::Fault;
    if (World.bProcessing) return StepResult::Deferred;
    Target=K;
    ReadySerial=0;
    Installed.reset();
    World.bFrozen=true;
    World.Requests.Reset();
    World.NpcRequests.Reset();
    return StepResult::Done;
}

StepResult FCombatCheckpointParticipant::RestoreCheckpointValue(const FCombatCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K)
{
    if (Target!=K || !ValidateCheckpointValue(V,M,K)) return StepResult::Fault;
    if (Installed)
    {
        TArray<uint8> Before,After;
        return FCombatCheckpointValue::Encode(*Installed,Before) && FCombatCheckpointValue::Encode(V,After) &&
            Before==After ? StepResult::Done : StepResult::Fault;
    }
    Installed=V;
    return StepResult::Done;
}

StepResult FCombatCheckpointParticipant::RebuildBindings(const RestoreKey& K)
{
    if (Target!=K || !Installed) return StepResult::Fault;
    if (ReadySerial) return CaptureReadiness(K) ? StepResult::Done : StepResult::Fault;
    if (!World.IsCombatReady() || World.Bindings.PlayerKey.RecoveryGeneration!=K.recoveryGeneration)
        return StepResult::Deferred;
    const auto& V=*Installed;
    if (World.Step || World.bProcessing || World.Members.Num()!=V.Members.Num() || !World.Flights.IsEmpty() ||
        World.ConfigRevision!=V.ConfigRevision || World.Bindings.PlayerKey.SpatialRevision!=V.SpatialRevision)
        return StepResult::Fault;
    for (int32 I=0;I<World.Members.Num();++I)
    {
        const auto& M=World.Members[I];
        const auto& Item=V.Members[I];
        if (M.Key.Entity!=Item.Life.State.key.entity || M.Key.RecoveryGeneration!=K.recoveryGeneration ||
            M.bStory!=(Item.Life.State.role==experiment::CombatRole::StoryParticipant) ||
            (!M.bStory && M.Vital->CaptureState().State.role!=Item.Life.State.role) ||
            (M.Weapon.IsValid() ? M.Weapon->ReadWeapon().Entity : 0)!=Item.Weapon.Entity)
            return StepResult::Fault;
    }
    TArray<AExperimentProjectile*> Spawned;
    for (auto Flight:V.Flights)
    {
        Flight.Action.source=FCombatDataMapper::ToCore(World.Bindings.PlayerKey);
        auto* P=World.GetWorld()->SpawnActor<AExperimentProjectile>();
        if (!P || Flight.Launch.frame!=World.Frame || !P->InitializeLaunch(Flight,*World.Settings))
        {
            if (P) P->Destroy();
            for (auto* Prior:Spawned) Prior->Destroy();
            return StepResult::Fault;
        }
        Spawned.Add(P);
    }
    for (auto* Flight:Spawned) World.Flights.Add(Flight);
    World.Reserved.Reset();
    for (const auto Id:V.Reserved) World.Reserved.Add(Id);
    for (int32 I=0;I<World.Members.Num();++I)
    {
        auto& M=World.Members[I];
        if (M.bStory) continue;
        const auto& Saved=V.Members[I];
        const auto Current=FCombatDataMapper::ToCore(M.Key);
        M.LastAction=Saved.LastAction;
        M.Vital->Runtime=Saved.Life;
        M.Vital->Runtime.State.key=Current;
        M.Vital->PendingLanding.reset();
        M.Previous=M.Current=FCombatSegment::Body(*M.Character->GetCapsuleComponent());
        if (!M.Weapon.IsValid()) continue;
        auto& Weapon=M.Weapon->Runtime;
        Weapon=Saved.Weapon;
        Weapon.Bearer=Current;
        if (Weapon.Swing)
        {
            Weapon.Swing->Action.source=Weapon.Swing->Cut.Action.source=Current;
            for (auto& Hit:Weapon.Swing->Damaged)
                for (const auto& Other:World.Members)
                    if (Other.Key.Entity==Hit.entity) Hit=FCombatDataMapper::ToCore(Other.Key);
        }
        M.Weapon->Display();
    }
    World.Step=V.Step;
    World.bFrozen=false;
    ReadySerial=World.Bindings.PlayerKey.BindingRevision;
    return StepResult::Done;
}

std::optional<ReadinessProof> FCombatCheckpointParticipant::CaptureReadiness(const RestoreKey& K) const
{
    if (!Installed || Target!=K || !ReadySerial || !World.IsCombatReady() ||
        World.Bindings.PlayerKey.RecoveryGeneration!=K.recoveryGeneration ||
        World.Bindings.PlayerKey.BindingRevision!=ReadySerial || !World.Hero->ConsumeAttack.IsBoundToObject(&World) ||
        !World.Hero->SampleStatus.IsBoundToObject(&World) || !World.Hero->SampleCombat.IsBoundToObject(&World))
        return {};
    // VerifyRestoredCut runs before B12 releases its continuation barrier.
    // A drain or a foreign freeze still cannot attest a live rebuild.
    if (World.bFrozen && (!Frozen || Frozen->run!=K.run || Frozen->recoveryGeneration!=K.recoveryGeneration ||
        Frozen->stableBatch!=World.Step ||
        !World.Spatial->GetCheckpointParticipant().IsCaptureFrozen())) return {};
    return ReadinessProof{K,GetVersion(),ReadySerial,true};
}
