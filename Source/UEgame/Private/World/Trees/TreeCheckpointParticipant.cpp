#include "World/Trees/TreeCheckpointParticipant.h"
#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "World/Trees/TreeMotionComponent.h"
#include "Combat/CombatCheckpointParticipant.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

using namespace experiment::checkpoint;

namespace
{
// Cut IDs are allocated across the forest. Both sides of a split may retain
// the same opening, but a different material lineage can never own it.
bool ClaimsOpening(TMap<uint64,uint64>& Owners,uint64 CutId,uint64 Lineage,uint64 LastCut)
{
    if (!CutId || CutId>LastCut || !Lineage) return false;
    return Owners.FindOrAdd(CutId,Lineage)==Lineage;
}

bool MatchesWoodBudget(const FTreeCheckpointValue& Forest,const FWeaponCutProgress& Budget)
{
    if (Budget.Entries.empty()) return true;
    TMap<uint64,uint64> Owners;
    TSet<uint64> Roots;
    for (const auto& Item:Forest.Trees)
    {
        const auto& Wood=Item.State.Wood;
        if (Wood.kind!=experiment::TimberKind::Log) Roots.Add(Wood.lineage);
        for (const auto& Cut:Wood.cuts)
            if (!ClaimsOpening(Owners,Cut.id,Wood.lineage,Forest.LastCut)) return false;
    }
    // Thinning or retiring a log can remove the last visible copy of a cut.
    // Keep that spent depth, while rejecting conflicting claims even then.
    for (const auto& Spent:Budget.Entries)
        if (!Roots.Contains(Spent.Lineage) ||
            !ClaimsOpening(Owners,Spent.CutId,Spent.Lineage,Forest.LastCut)) return false;
    return true;
}
}

FTreeCheckpointParticipant& UTreeWorldComponent::GetCheckpointParticipant()
{
    if (!Checkpoint) Checkpoint=MakeShared<FTreeCheckpointParticipant>(*this);
    return *Checkpoint;
}

DomainVersion FTreeCheckpointParticipant::GetVersion() const
{
    return {Domain::Trees,1,IsValid(World.Settings) ? uint64(World.Settings->Revision) : 0,World.Revision};
}

bool FTreeCheckpointParticipant::AppendInventory(experiment::ExperimentPhase Phase,const FCheckpointEnvelope* Saved,
    FCheckpointWorldInventory& Out) const
{
    if (!World.IsForestReady() || World.Pending) return false;
    auto Append=[&](const FTreeMaterialState& State){
        Out.Entities.Add({State.Key.entity,State.Key.generation,EntityState::Present,
            State.Wood.kind!=experiment::TimberKind::Log});
    };
    if (!Saved)
    {
        for (auto Tree:World.Forest)
        {
            if (!IsValid(Tree)) return false;
            Append(Tree->CaptureMaterial());
        }
        for (auto Id:World.Retired) Out.Entities.Add({Id,1,EntityState::Retired,false});
        Out.Domains.Add(GetVersion());
        return true;
    }
    const auto* Section=Saved->Domains.FindByPredicate([](const auto& D){return D.Version.domain==Domain::Trees;});
    if (!Section || Phase!=Saved->Session.state.phase) return false;
    const auto V=FTreeCheckpointValue::Decode(Section->Data);
    if (!V || V->ConfigRevision!=uint64(World.Settings->Revision) || V->Run!=World.RunId ||
        V->SpatialRevision!=Saved->SpatialRevision || V->Capture!=Saved->Barrier.captureId) return false;
    const auto* Combat=Saved->Domains.FindByPredicate([](const auto& D){return D.Version.domain==Domain::Combat;});
    if (Combat)
    {
        const auto Fight=FCombatCheckpointValue::Decode(Combat->Data);
        if (!Fight || Fight->Members.IsEmpty()) return false;
        const auto& Swing=Fight->Members[0].Weapon.Swing;
        if (Swing && (Swing->Cut.LimitCm!=World.GetCutLimitCm() || !MatchesWoodBudget(*V,Swing->Cut)))
            return false;
    }
    for (const auto& Item:V->Trees) Append(Item.State);
    for (auto Id:V->Retired) Out.Entities.Add({Id,1,EntityState::Retired,false});
    Out.Domains.Add({Domain::Trees,1,V->ConfigRevision,V->Revision});
    return true;
}

StepResult FTreeCheckpointParticipant::FreezeForCapture(const FBarrier& B,FProof& Proof)
{
    if (B.run!=World.RunId || B.recoveryGeneration!=World.RecoveryId || !B.captureId || !B.freezeToken ||
        !FMath::IsFinite(B.logicalWorldSeconds) || B.logicalWorldSeconds<0 || !World.DriverEpoch ||
        !World.DriverGeneration || !World.bReady || !IsInGameThread()) return StepResult::Fault;
    if (World.bBarrier || World.Pending || (Frozen && *Frozen!=B)) return StepResult::Deferred;
    Frozen=B;
    World.DiscardPendingAudio();
    World.bFrozen=true;
    Proof={B,GetVersion(),true,true,true};
    return StepResult::Done;
}

std::optional<FTreeCheckpointValue> FTreeCheckpointParticipant::CaptureCheckpointValue(
    const FManifest& Manifest,const FProof& Proof) const
{
    if (!World.bFrozen || Frozen!=Proof.barrier || !CanCapture(Manifest,Proof,GetVersion())) return {};
    FTreeCheckpointValue V{uint64(World.Settings->Revision),World.Revision,World.DriverEpoch,World.DriverGeneration,
        World.NextRegion,World.NextCut,World.Serial,World.Center,World.Radius,{},Frozen->run,Frozen->recoveryGeneration,
        Frozen->captureId,Manifest.spatialRevision,Frozen->logicalWorldSeconds,World.Retired};
    for (const auto Tree:World.Forest)
    {
        if (!IsValid(Tree) || !IsValid(Tree->Geometry()) || !Tree->Geometry()->ValidateStagedBody(true) ||
            Tree->Geometry()->CollisionSnapshot().Revision!=Tree->CaptureMaterial().Key.geometryRevision) return {};
        V.Trees.Add({Tree->CaptureMaterial(),Tree->Motion()->CaptureMotion(),Tree->GetActorTransform()});
    }
    if (!Validate(V,Manifest)) return {};
    return V;
}

void FTreeCheckpointParticipant::ReleaseFreeze(const FBarrier& B) noexcept
{
    if (Frozen!=B) return;
    Frozen.reset();
    World.bFrozen=false;
}

bool FTreeCheckpointParticipant::Validate(const FTreeCheckpointValue& V,const FManifest& M) const
{
    const DomainVersion Required{Domain::Trees,1,V.ConfigRevision,V.Revision};
    if (!IsValid(World.Settings) || !World.Settings->ValidateConfig() || V.Trees.IsEmpty() ||
        !V.Run || V.Run!=World.RunId || V.Run!=M.barrier.run || V.Recovery!=M.barrier.recoveryGeneration ||
        !V.Capture || V.Capture!=M.barrier.captureId || !V.SpatialRevision || V.SpatialRevision!=M.spatialRevision ||
        V.LogicalSeconds!=M.barrier.logicalWorldSeconds || !FMath::IsFinite(V.LogicalSeconds) || V.LogicalSeconds<0 ||
        V.Center!=World.Center || V.Radius!=World.Radius || V.ConfigRevision!=uint64(World.Settings->Revision) ||
        !V.Generation || !V.Epoch || !V.Revision || V.LastCut==MAX_uint64 || V.LastRegion==MAX_uint64 ||
        V.Serial==MAX_uint64 || std::count(M.versions.begin(),M.versions.end(),Required)!=1 ||
        std::count_if(M.versions.begin(),M.versions.end(),[](const auto& D){return D.domain==Domain::Trees;})!=1)
        return false;
    TSet<uint64> Entities,Regions,Roots;
    TMap<uint64,uint64> Openings;
    for (auto Entity:V.Retired)
    {
        if (!Entity || Entity==MAX_uint64 || Entities.Contains(Entity) ||
            std::count(M.entities.begin(),M.entities.end(),EntityVersion{Entity,1,EntityState::Retired,false})!=1)
            return false;
        Entities.Add(Entity);
    }
    for (const auto& Item:V.Trees)
    {
        const auto& Key=Item.State.Key;
        const auto& Wood=Item.State.Wood;
        const auto& Motion=Item.Motion;
        if (!Key.entity || Key.entity==MAX_uint64 || Key.generation!=1 || !Key.geometryRevision || !Key.poseRevision ||
            Entities.Contains(Key.entity) || !Item.Pose.IsValid() || !Item.Pose.GetScale3D().Equals(FVector::OneVector) ||
            Motion.Direction.ContainsNaN() || !FMath::IsFinite(Motion.Remaining) || Motion.Remaining<0 ||
            !FMath::IsFinite(Motion.RetrySeconds) || Motion.RetrySeconds<0 ||
            Motion.RetrySeconds>World.Settings->RecheckSeconds || Motion.Mode>ETreeMotion::Settled ||
            Motion.Block>ETreeBlock::Unresolved || Wood.kind>experiment::TimberKind::Log ||
            (Wood.kind==experiment::TimberKind::Log)!=(Motion.Mode!=ETreeMotion::Stationary) ||
            ((Motion.Mode==ETreeMotion::Separate || Motion.Mode==ETreeMotion::Fall) &&
                (!Motion.Direction.IsNormalized() || !(Motion.Remaining>0))) ||
            (Motion.Mode==ETreeMotion::Fall && Motion.Remaining>UE_DOUBLE_PI/2) ||
            (Motion.Mode==ETreeMotion::Separate && Motion.Remaining>World.Settings->SeparationCm) ||
            Wood.base<0 || Wood.top>World.Settings->HeightCm/100. ||
            Wood.outline.size()!=size_t(World.Settings->Sides) || size_t(Item.State.RegionIds.Num())!=Wood.solid.size() ||
            !experiment::TreeCutGeometry::ValidateMaterial(Wood,World.Settings->MinimumBridgeCm2/1.e4)) return false;
        const bool bInitial=Wood.kind!=experiment::TimberKind::Log;
        if (bInitial!=(Key.entity==Wood.lineage) ||
            std::count(M.entities.begin(),M.entities.end(),
                EntityVersion{Key.entity,Key.generation,EntityState::Present,bInitial})!=1) return false;
        Entities.Add(Key.entity);
        if (bInitial)
        {
            const auto* Trunk=Cast<ATreeMaterialActor>(World.FindMaterialActor(Key.entity));
            if (!Trunk || Trunk->CaptureMaterial().Wood.kind==experiment::TimberKind::Log ||
                !Trunk->GetActorTransform().Equals(Item.Pose) || Wood.base!=0. ||
                (Wood.kind==experiment::TimberKind::Standing)!=(Wood.top==World.Settings->HeightCm/100.)) return false;
            Roots.Add(Key.entity);
        }
        for (const auto& Other:V.Trees)
        {
            if (&Other==&Item) break;
            const auto& Peer=Other.State.Wood;
            if (Wood.lineage==Peer.lineage && Wood.base<Peer.top && Peer.base<Wood.top) return false;
        }
        const auto Radius=Wood.outline[0].x;
        if (!(Radius>0) || Radius>World.Settings->RadiusCm/100.) return false;
        for (size_t I=0;I<Wood.outline.size();++I)
        {
            const double Angle=2*UE_DOUBLE_PI*I/Wood.outline.size();
            if (!FMath::IsNearlyEqual(Wood.outline[I].x,FMath::Cos(Angle)*Radius,1.e-9) ||
                !FMath::IsNearlyEqual(Wood.outline[I].y,FMath::Sin(Angle)*Radius,1.e-9)) return false;
        }
        for (const auto Id:Item.State.RegionIds)
        {
            if (!Id || Id>V.LastRegion || Regions.Contains(Id)) return false;
            Regions.Add(Id);
        }
        for (const auto& Cut:Wood.cuts)
            if (!ClaimsOpening(Openings,Cut.id,Wood.lineage,V.LastCut)) return false;
    }
    for (const auto& Item:V.Trees)
        if (!Roots.Contains(Item.State.Wood.lineage)) return false;
    for (auto Tree:World.Forest)
        if (!IsValid(Tree) || !Roots.Contains(Tree->CaptureMaterial().Wood.lineage)) return false;
    return true;
}

bool FTreeCheckpointParticipant::ValidateCheckpointValue(const FTreeCheckpointValue& V,
    const FManifest& M,const FRestore& K) const
{
    return K.run && K.run==World.RunId && M.barrier.run==K.run && K.sourceCaptureId &&
        K.sourceCaptureId==M.barrier.captureId && K.restoreId && K.continuationId &&
        K.recoveryGeneration>M.barrier.recoveryGeneration && (Target==K || K.recoveryGeneration>World.RecoveryId) &&
        Validate(V,M);
}

StepResult FTreeCheckpointParticipant::CancelAndDrain(const FRestore& K)
{
    if (!IsInGameThread() || World.bBarrier || !K.run || K.run!=World.RunId || !K.restoreId || !K.sourceCaptureId ||
        !K.continuationId) return StepResult::Fault;
    if (Target==K) return StepResult::Done;
    if (K.recoveryGeneration<=World.RecoveryId) return StepResult::Fault;
    World.bReady=false;
    World.DiscardPendingAudio();
    World.AbortPreparedStep();
    World.bFrozen=false;
    World.RecoveryId=K.recoveryGeneration;
    Target=K;
    Installed.reset();
    Frozen.reset();
    bReady=false;
    return StepResult::Done;
}

StepResult FTreeCheckpointParticipant::RestoreCheckpointValue(const FTreeCheckpointValue& V,
    const FManifest& M,const FRestore& K)
{
    if (Target!=K || !ValidateCheckpointValue(V,M,K)) return StepResult::Fault;
    if (Installed)
    {
        TArray<uint8> A,B;
        if (!FTreeCheckpointValue::Encode(*Installed,A) || !FTreeCheckpointValue::Encode(V,B) || A!=B)
            return StepResult::Fault;
    }
    else Installed=V;
    return StepResult::Done;
}

StepResult FTreeCheckpointParticipant::RebuildBindings(const FRestore& K)
{
    if (Target!=K || !Installed || !IsInGameThread() || World.bBarrier || RebuildSerial==MAX_uint64)
        return StepResult::Fault;
    if (bReady) return CaptureReadiness(K) ? StepResult::Done : StepResult::Fault;
    World.AbortPreparedStep();
    const auto& V=*Installed;
    for (const auto& Item:V.Trees)
    {
        auto* Tree=World.SpawnMaterial(Item.Pose);
        if (!Tree || !World.Stage(*Tree,Item.State)) { World.AbortPreparedStep(); return StepResult::Fault; }
    }
    for (const auto Body:World.Staged)
        if (!Body->ActivatePreparedGeometry(true)) { World.AbortPreparedStep(); return StepResult::Fault; }
    TGuardValue<bool> Guard(World.bBarrier,true);
    for (auto Tree:World.Forest) if (IsValid(Tree)) Tree->Destroy();
    World.Forest=MoveTemp(World.NewActors);
    for (int32 I=0;I<World.Forest.Num();++I)
    {
        World.Forest[I]->ApplyPreparedMaterial(FTreeMaterialState(V.Trees[I].State),World.Staged[I]);
        World.Forest[I]->Motion()->CommitMotionSegment(V.Trees[I].Motion);
    }
    World.Staged.Reset();
    World.LastPrefix.reset();
    World.NextCut=V.LastCut;
    World.Retired=V.Retired;
    World.NextRegion=V.LastRegion;
    World.Serial=V.Serial;
    World.Revision=V.Revision;
    World.DriverEpoch=V.Epoch;
    World.DriverGeneration=V.Generation;
    World.bReady=bReady=true;
    ++RebuildSerial;
    return StepResult::Done;
}

std::optional<ReadinessProof> FTreeCheckpointParticipant::CaptureReadiness(const FRestore& K) const
{
    if (!bReady || Target!=K || !Installed || !World.IsForestReady() || World.RecoveryId!=K.recoveryGeneration ||
        (World.bFrozen && (!Frozen || Frozen->run!=K.run || Frozen->recoveryGeneration!=K.recoveryGeneration)) ||
        World.Revision!=Installed->Revision || World.Forest.Num()!=Installed->Trees.Num()) return {};
    for (int32 I=0;I<World.Forest.Num();++I)
    {
        auto* Tree=World.Forest[I].Get();
        const auto& Item=Installed->Trees[I];
        if (!IsValid(Tree) || Tree->CaptureMaterial().Key!=Item.State.Key || !IsValid(Tree->Geometry()) ||
            Tree->Geometry()->CollisionSnapshot().Revision!=Item.State.Key.geometryRevision ||
            !Tree->GetActorTransform().Equals(Item.Pose) || !Tree->Geometry()->ValidateStagedBody(true)) return {};
    }
    return ReadinessProof{K,GetVersion(),RebuildSerial,true};
}
