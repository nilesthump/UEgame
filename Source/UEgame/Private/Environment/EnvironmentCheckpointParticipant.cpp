#include "Environment/EnvironmentCheckpointParticipant.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeCheckpointParticipant.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

using namespace experiment::checkpoint;

FEnvironmentCheckpointParticipant& UEnvironmentWorldComponent::GetCheckpointParticipant()
{
    if (!Checkpoint) Checkpoint=MakeShared<FEnvironmentCheckpointParticipant>(*this);
    return *Checkpoint;
}

DomainVersion FEnvironmentCheckpointParticipant::GetVersion() const
{
    return {Domain::Environment,1,uint64(World.ConfigRevision),World.Runtime.Revision};
}

bool FEnvironmentCheckpointParticipant::AppendInventory(experiment::ExperimentPhase Phase,
    const FCheckpointEnvelope* Saved,FCheckpointWorldInventory& Out) const
{
    if (!World.IsEnvironmentReady() || World.Pending) return false;
    const auto Add=[&](const FEnvironmentRuntime& State)
    {
        using EPhase=experiment::ExperimentPhase;
        const bool bNew=State.Clock.schedule==experiment::RainSchedule::None;
        if (((Phase==EPhase::Rescue || Phase==EPhase::Preparing) && bNew) ||
            (Phase==EPhase::Revisit && (!bNew || State.Mode!=EEnvironmentMode::Live))) return false;
        for (const auto& Layout:State.Layout)
            Out.Entities.Add({Layout.Entity,1,EntityState::Present,!Layout.bShoot});
        Out.Domains.Add({Domain::Environment,1,uint64(World.ConfigRevision),State.Revision});
        return true;
    };
    if (!Saved)
    {
        FEnvironmentBoundary Frame;
        return World.CapturePaths(Frame,{},0.) && Add(World.Runtime);
    }
    const auto* Env=Saved->Domains.FindByPredicate([](const auto& D){return D.Version.domain==Domain::Environment;});
    const auto* Trees=Saved->Domains.FindByPredicate([](const auto& D){return D.Version.domain==Domain::Trees;});
    if (!Env || !Trees || Phase!=Saved->Session.state.phase) return false;
    const auto Value=FEnvironmentCheckpointValue::Decode(Env->Data);
    const auto Wood=FTreeCheckpointValue::Decode(Trees->Data);
    if (!Value || !Wood || Value->ConfigRevision!=uint64(World.ConfigRevision) ||
        Value->Capture!=Saved->Barrier.captureId || Value->Capture!=Wood->Capture ||
        Value->LogicalSeconds!=Saved->Barrier.logicalWorldSeconds || Value->LogicalSeconds!=Wood->LogicalSeconds ||
        Value->SpatialRevision!=Saved->SpatialRevision || Value->SpatialRevision!=Wood->SpatialRevision ||
        Value->Runtime.Lease!=FEnvironmentDriverLease{Wood->Run,Wood->Recovery,Wood->Epoch,Wood->Generation} ||
        Value->Runtime.Lease.Run!=Saved->Barrier.run ||
        Value->Runtime.Lease.Recovery!=Saved->Barrier.recoveryGeneration) return false;
    const auto& State=Value->Runtime;
    size_t Expected=State.Layout.Num();
    for (const auto& Tree:Wood->Trees)
    {
        const auto& Body=Tree.State;
        for (const auto Region:Body.RegionIds)
        {
            const experiment::EnvironmentRegionId Id{Body.Wood.lineage,Region};
            size_t I=0;
            while (I<State.Materials.size() && State.Materials[I].id!=Id) ++I;
            const auto ExpectedKind=Body.Wood.kind==experiment::TimberKind::Stump ? experiment::FuelKind::Stump :
                Body.Wood.kind==experiment::TimberKind::Log ? experiment::FuelKind::Log : experiment::FuelKind::Wood;
            if (I==State.Materials.size() || State.Bindings[I].Key!=Body.Key ||
                State.Materials[I].kind!=ExpectedKind) return false;
            ++Expected;
        }
    }
    return Expected==State.Materials.size() && Add(State);
}

StepResult FEnvironmentCheckpointParticipant::FreezeForCapture(const FBarrier& Barrier,FProof& Proof)
{
    const auto& State=World.Runtime;
    if (!IsInGameThread() || !Barrier.run || !Barrier.captureId || !Barrier.freezeToken ||
        !FMath::IsFinite(Barrier.logicalWorldSeconds) || Barrier.logicalWorldSeconds<0 ||
        State.Lease.Run!=Barrier.run || State.Lease.Recovery!=Barrier.recoveryGeneration ||
        State.Mode==EEnvironmentMode::Inactive || (Target && !bReady)) return StepResult::Fault;
    if (World.Pending || (Frozen && *Frozen!=Barrier)) return StepResult::Deferred;
    World.bFrozen=true;
    Frozen=Barrier;
    Proof={Barrier,GetVersion(),true,true,true};
    return StepResult::Done;
}

bool FEnvironmentCheckpointParticipant::Validate(const FEnvironmentCheckpointValue& V,const FManifest& M) const
{
    using namespace experiment;
    const auto& State=V.Runtime;
    const DomainVersion Expected{Domain::Environment,1,V.ConfigRevision,State.Revision};
    if (!IsValid(World.Settings) || World.Settings->Revision!=int64(V.ConfigRevision) ||
        World.Space!=V.SpatialRevision || M.spatialRevision!=V.SpatialRevision || V.Capture!=M.barrier.captureId ||
        V.LogicalSeconds!=M.barrier.logicalWorldSeconds ||
        !V.Center.Equals(World.Center) || !FMath::IsNearlyEqual(V.RadiusCm,World.RadiusCm) ||
        State.Lease.Run!=M.barrier.run || State.Lease.Recovery!=M.barrier.recoveryGeneration ||
        !CanCapture(M,{M.barrier,Expected,true,true,true},Expected)) return false;
    TArray<uint8> Payload;
    if (!FEnvironmentCheckpointValue::Encode(V,Payload)) return false;
    const bool bNew=State.Clock.schedule==RainSchedule::None;
    if ((State.Lease.Epoch!=(bNew ? 2u : 1u)) || (State.LayoutRevision!=0)!=bNew ||
        (V.Outcome.has_value()!=(bNew || State.Mode==EEnvironmentMode::Sealed)) ||
        ((State.Mode!=EEnvironmentMode::Live || bNew) && !State.Token) ||
        (bNew && State.Mode!=EEnvironmentMode::Standby && State.Mode!=EEnvironmentMode::Live) ||
        (State.Mode==EEnvironmentMode::Standby && !bNew)) return false;
    if (V.Outcome && (!EnvironmentOutcomeRules::BuildRevisitPlan(*V.Outcome,V.Outcome->key,World.Settings->GrassKg,
        World.Settings->DamageCellCm*.01) || V.Outcome->key.epoch!=1 || V.Outcome->key.revision>State.Revision))
        return false;
    TSet<uint64> Grass;
    for (const auto& Layout:State.Layout)
    {
        if (Grass.Contains(Layout.Entity) || Layout.Transform.GetUnitAxis(EAxis::Z).Dot(
            (Layout.Transform.GetLocation()-V.Center).GetSafeNormal())<.9999) return false;
        Grass.Add(Layout.Entity);
    }
    TSet<TPair<uint64,uint64>> Unique;
    for (size_t I=0;I<State.Materials.size();++I)
    {
        const auto& Fuel=State.Materials[I];
        const auto& Binding=State.Bindings[I];
        const auto Key=Binding.Key;
        const TPair<uint64,uint64> Identity{Fuel.id.lineage,Fuel.id.region};
        if (Unique.Contains(Identity) || Binding.Origin.lineage!=Fuel.id.lineage ||
            std::count_if(M.entities.begin(),M.entities.end(),[&](const auto& E){
                return E.entity==Key.entity && E.generation==Key.generation && E.state==EntityState::Present;
            })!=1) return false;
        Unique.Add(Identity);
        if (Fuel.kind==FuelKind::Grass && (Fuel.id.lineage!=Key.entity || Fuel.id.region!=1 ||
            Key!=material::GeometryKey{Key.entity,1,1,1} || Binding.Origin!=Fuel.id || !Grass.Remove(Key.entity)))
            return false;
        const double Wet=State.Clock.rainEvents==1 ? 1. : State.Clock.rainEvents==2 ?
            FMath::Max(0.,1.-(State.Clock.seconds-300.)/World.Settings->DrySeconds) : 0.;
        if (!FMath::IsNearlyEqual(Fuel.wetness,Wet,1.e-8) ||
            (State.Clock.rainEvents==1 && Fuel.intensity>EnvironmentRules::RainCap(State.Clock.seconds)) ||
            (State.Clock.rainEvents==2 && Wet>0 && Fuel.intensity>0) ||
            !FMath::IsNearlyEqual(Fuel.charred,1.-Fuel.remaining/Fuel.capacity,1.e-6)) return false;
    }
    for (const auto& Mark:State.History)
        if (Mark.spatialRevision!=V.SpatialRevision || Mark.last>State.Clock.seconds) return false;
    return Grass.IsEmpty();
}

std::optional<FEnvironmentCheckpointValue> FEnvironmentCheckpointParticipant::CaptureCheckpointValue(
    const FManifest& M,const FProof& P) const
{
    if (!World.bFrozen || World.Pending || Frozen!=P.barrier || !CanCapture(M,P,GetVersion())) return {};
    FEnvironmentCheckpointValue V{uint64(World.ConfigRevision),World.Space,World.Center,World.RadiusCm,
        World.Runtime,{},M.barrier.captureId,M.barrier.logicalWorldSeconds};
    if (World.Outcome) V.Outcome=*World.Outcome;
    if (!Validate(V,M)) return {};
    return V;
}

void FEnvironmentCheckpointParticipant::ReleaseFreeze(const FBarrier& Barrier) noexcept
{
    if (Frozen!=Barrier) return;
    World.bFrozen=false;
    Frozen.reset();
}

bool FEnvironmentCheckpointParticipant::ValidateCheckpointValue(const FEnvironmentCheckpointValue& V,
    const FManifest& M,const FRestore& Key) const
{
    return Key.run && Key.run==World.Runtime.Lease.Run && M.barrier.run==Key.run && Key.sourceCaptureId &&
        M.barrier.captureId==Key.sourceCaptureId && Key.continuationId && Key.restoreId &&
        Key.recoveryGeneration>M.barrier.recoveryGeneration &&
        (Target==Key || Key.recoveryGeneration>World.Runtime.Lease.Recovery) && Validate(V,M);
}

StepResult FEnvironmentCheckpointParticipant::CancelAndDrain(const FRestore& Key)
{
    if (!IsInGameThread() || Key.run!=World.Runtime.Lease.Run || !Key.run || !Key.sourceCaptureId ||
        !Key.restoreId || !Key.continuationId) return StepResult::Fault;
    if (Key==Target) return StepResult::Done;
    if (Key.recoveryGeneration<=World.Runtime.Lease.Recovery) return StepResult::Fault;
    World.AbortAdvance(World.Runtime.Lease);
    World.bFrozen=true;
    World.Runtime.Lease.Recovery=Key.recoveryGeneration;
    Frozen.reset();
    Installed.reset();
    Target=Key;
    bReady=false;
    return StepResult::Done;
}

StepResult FEnvironmentCheckpointParticipant::RestoreCheckpointValue(const FEnvironmentCheckpointValue& V,
    const FManifest& Manifest,const FRestore& Key)
{
    if (Key!=Target || !ValidateCheckpointValue(V,Manifest,Key)) return StepResult::Fault;
    if (Installed)
    {
        TArray<uint8> A,B;
        if (!FEnvironmentCheckpointValue::Encode(*Installed,A) || !FEnvironmentCheckpointValue::Encode(V,B) || A!=B)
            return StepResult::Fault;
    }
    else Installed=V;
    return StepResult::Done;
}

StepResult FEnvironmentCheckpointParticipant::RebuildBindings(const FRestore& Key)
{
    if (!IsInGameThread() || Target!=Key || !Installed || !World.Forest.IsValid() || Serial==MAX_uint64)
        return StepResult::Fault;
    if (bReady) return CaptureReadiness(Key) ? StepResult::Done : StepResult::Fault;
    if (!World.Forest->GetCheckpointParticipant().CaptureReadiness(Key)) return StepResult::Deferred;
    const auto& V=*Installed;
    for (auto Patch:World.Patches) if (IsValid(Patch)) Patch->ResetForRun();
    World.Patches.Reset();
    for (const auto& Layout:V.Runtime.Layout) if (!World.SpawnPatch(Layout)) return StepResult::Fault;
    // The payload is already integrated. BeginEpoch would reset fire and rain.
    World.Runtime=V.Runtime;
    World.Runtime.Lease.Recovery=Key.recoveryGeneration;
    World.Outcome.Reset();
    if (V.Outcome)
    {
        auto Old=MakeShared<experiment::EnvironmentOutcome>(*V.Outcome);
        Old->key.recovery=Key.recoveryGeneration;
        World.Outcome=Old;
    }
    FEnvironmentBoundary Current;
    if (!World.CapturePaths(Current,{},0) ||
        !World.Forest->BindDriver(World.Runtime.Lease.Epoch,World.Runtime.Lease.Generation)) return StepResult::Fault;
    ++Serial;
    bReady=true;
    World.bFrozen=false;
    return StepResult::Done;
}

std::optional<ReadinessProof> FEnvironmentCheckpointParticipant::CaptureReadiness(const FRestore& Key) const
{
    FEnvironmentBoundary Current;
    if (Target!=Key || !Installed || !bReady || World.Runtime.Lease.Recovery!=Key.recoveryGeneration ||
        (World.bFrozen && (!Frozen || Frozen->run!=Key.run || Frozen->recoveryGeneration!=Key.recoveryGeneration)) ||
        World.Runtime.Revision!=Installed->Runtime.Revision || World.Pending || !World.CapturePaths(Current,{},0) ||
        !World.Forest->GetCheckpointParticipant().CaptureReadiness(Key)) return {};
    return ReadinessProof{Key,GetVersion(),Serial,true};
}
