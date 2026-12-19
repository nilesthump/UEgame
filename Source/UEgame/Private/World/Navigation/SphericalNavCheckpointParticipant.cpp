#include "World/Navigation/SphericalNavCheckpointParticipant.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Navigation/SphericalNavigationConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"

using namespace experiment::checkpoint;

namespace
{
bool LedgerMatches(const FSphericalNavCheckpointValue& V,const CheckpointManifest& M)
{
    TMap<uint64,const EntityVersion*> Current;
    TSet<TPair<uint64,uint64>> All;
    for (const auto& E:M.entities)
    {
        // An entity can have retired generations alongside its current generation.
        const auto Key=MakeTuple(static_cast<uint64>(E.entity),static_cast<uint64>(E.generation));
        if (All.Contains(Key)) return false;
        All.Add(Key);
        if (E.state!=EntityState::Present) continue;
        if (Current.Contains(E.entity)) return false;
        Current.Add(E.entity,&E);
    }
    for (const auto& G:V.Geometry)
    {
        if (G.Present)
        {
            const auto* Slot=Current.Find(G.Key.entity);
            if (!Slot || (*Slot)->generation!=G.Key.generation) return false;
        }
        else if (!All.Contains(MakeTuple(static_cast<uint64>(G.Key.entity),static_cast<uint64>(G.Key.generation)))) return false;
    }
    for (const auto& G:V.Goals)
    {
        const auto* Slot=Current.Find(G.Entity);
        if (!Slot || (*Slot)->generation!=G.Generation) return false;
    }
    return true;
}
}

bool FSphericalNavCheckpointParticipant::CanBindWorld(const ASphericalWorldRoot& InRoot,
    const USphericalNavigationConfig& InConfig,uint64 InRun,uint64 InGeneration) const
{
    if (!InRun || Frozen || RetiredRuns.Contains(InRun)) return false;
    if (Run!=InRun) return !IsRecovering();
    return Generation==InGeneration && Root.Get()==&InRoot && Config.Get()==&InConfig;
}

void FSphericalNavCheckpointParticipant::BindWorld(ASphericalWorldRoot& InRoot,
    const USphericalNavigationConfig& InConfig,uint64 InRun,uint64 InGeneration)
{
    if (Target && Target->run==InRun && Target->recoveryGeneration==InGeneration &&
        Root.Get()==&InRoot && Config.Get()==&InConfig) return;
    if (Run && Run!=InRun) { RetiredRuns.Add(Run); Resolve={}; }
    Root=&InRoot; Config=&InConfig; Run=InRun; Generation=InGeneration;
    Frozen.reset(); Target.reset(); Installed.reset(); ReadyEpoch=ReadyRevision=0; bGeometryInstalled=false;
}

DomainVersion FSphericalNavCheckpointParticipant::GetVersion() const
{
    // Runtime tile revisions are local to each rebuilt mesh. The durable layout
    // is identified by its authored config, space and versioned geometry roster.
    return {Domain::Navigation,1,Config.IsValid()?static_cast<uint64>(Config->Revision):0,1};
}

StepResult FSphericalNavCheckpointParticipant::FreezeForCapture(const CaptureBarrier& B,FreezeProof& Proof)
{
    if (!IsInGameThread() || !Run || B.run!=Run || B.recoveryGeneration!=Generation || !B.captureId ||
        !B.freezeToken || !FMath::IsFinite(B.logicalWorldSeconds) || B.logicalWorldSeconds<0 ||
        !Nav.IsBound() || (Target && !ReadyEpoch)) return StepResult::Fault;
    if (Frozen && *Frozen!=B) return StepResult::Deferred;
    if (!Frozen)
    {
        if (CaptureSerial==MAX_uint64) return StepResult::Fault;
        ++CaptureSerial;
    }
    Frozen=B;
    const auto Build=Nav.GetBuildStatus();
    if (Build==ESphericalNavResult::PendingBuild) return StepResult::Deferred;
    if (Build!=ESphericalNavResult::Ready) return StepResult::Fault;
    Proof={B,GetVersion(),true,true,true};
    return StepResult::Done;
}

std::optional<FSphericalNavCheckpointValue> FSphericalNavCheckpointParticipant::CaptureCheckpointValue(
    const CheckpointManifest& M,const FreezeProof& P) const
{
    if (!Config.IsValid() || !Nav.IsBound() || Frozen!=P.barrier || !CanCapture(M,P,GetVersion()) ||
        M.spatialRevision!=Nav.Binding.SpatialRevision || Nav.GetBuildStatus()!=ESphericalNavResult::Ready)
        return std::nullopt;
    FSphericalNavCheckpointValue V{Config->GetPathName(),Nav.Binding.ConfigRevision,Nav.Binding.SpatialRevision};
    for (const auto& Pair:Nav.Obstacles)
    {
        const auto& S=Pair.Value;
        if (S.Present && (!S.Proxy.IsValid() || !S.Original.IsValid())) return std::nullopt;
        V.Geometry.Add({{Pair.Key,S.Generation,S.GeometryRevision,S.PoseRevision},S.Present});
    }
    Nav.RestoredGoals.GenerateValueArray(V.Goals);
    for (const auto& Pair:Nav.Routes)
    {
        const auto& R=Pair.Value;
        if (!R.Accepted) continue;
        if (!R.Agent.IsValid() || !R.Native->IsValid() || !R.World->IsValid()) return std::nullopt;
        V.Goals.Add(R.Goal);
    }
    V.Geometry.Sort([](const auto& A,const auto& B){ return A.Key.entity<B.Key.entity; });
    V.Goals.Sort([](const auto& A,const auto& B){ return A.Entity<B.Entity; });
    return LedgerMatches(V,M)?std::optional<FSphericalNavCheckpointValue>(MoveTemp(V)):std::nullopt;
}

void FSphericalNavCheckpointParticipant::ReleaseFreeze(const CaptureBarrier& B) noexcept
{
    if (Frozen==B) Frozen.reset();
}

bool FSphericalNavCheckpointParticipant::ValidateCheckpointValue(const FSphericalNavCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K) const
{
    if (!Run || !Root.IsValid() || !Config.IsValid() || !Root->GetResolvedFrame() || K.run!=Run || M.barrier.run!=Run ||
        !K.restoreId || !K.continuationId || !K.sourceCaptureId || K.sourceCaptureId!=M.barrier.captureId ||
        K.recoveryGeneration<=M.barrier.recoveryGeneration || (Target!=K && K.recoveryGeneration<=Generation) ||
        M.spatialRevision!=Root->GetSpatialRevision() || V.SpatialRevision!=M.spatialRevision ||
        V.ConfigPath!=Config->GetPathName() || V.ConfigRevision!=GetVersion().configRevision ||
        std::count(M.versions.begin(),M.versions.end(),GetVersion())!=1 ||
        std::count_if(M.versions.begin(),M.versions.end(),[](const auto& D){return D.domain==Domain::Navigation;})!=1)
        return false;
    if (!Resolve && V.Geometry.ContainsByPredicate([](const auto& G){ return G.Present; })) return false;
    TArray<uint8> Checked;
    if (!FSphericalNavCheckpointValue::Encode(V,Checked) || !LedgerMatches(V,M)) return false;
    const experiment::NavChartDomain Chart{*Root->GetResolvedFrame(),Config->MinimumUpCosine,
        Config->MinimumHeightMeters,Config->MaximumHeightMeters};
    for (const auto& Goal:V.Goals)
        if (!experiment::NavChartMath::WorldToNav(Chart,{Goal.WorldGoal.X/100.0,Goal.WorldGoal.Y/100.0,Goal.WorldGoal.Z/100.0}))
            return false;
    return true;
}

StepResult FSphericalNavCheckpointParticipant::CancelAndDrain(const RestoreKey& K)
{
    if (Target==K) return StepResult::Done;
    if (!Run || K.run!=Run || K.recoveryGeneration<=Generation || !K.sourceCaptureId || !K.restoreId ||
        !K.continuationId || !Root.IsValid() || !Config.IsValid()) return StepResult::Fault;
    Target=K; Generation=K.recoveryGeneration; ReadyEpoch=ReadyRevision=0; bGeometryInstalled=false;
    Frozen.reset(); Installed.reset();
    Nav.CancelAndDrain();
    return StepResult::Done;
}

StepResult FSphericalNavCheckpointParticipant::RestoreCheckpointValue(const FSphericalNavCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K)
{
    if (Target!=K || !ValidateCheckpointValue(V,M,K) || (Installed && *Installed!=V)) return StepResult::Fault;
    if (!Installed) Installed=V;
    return StepResult::Done;
}

StepResult FSphericalNavCheckpointParticipant::RebuildBindings(const RestoreKey& K)
{
    if (Target!=K || !Installed || !Root.IsValid() || !Config.IsValid()) return StepResult::Fault;
    if (!Root->GetResolvedFrameForRun(Run,Generation,Installed->SpatialRevision)) return StepResult::Deferred;
    if (!Nav.Binding.Epoch && !Nav.PrepareNavigationInternal(Run,Generation,*Root.Get(),*Config.Get())) return StepResult::Fault;
    if (Nav.GetBuildStatus()==ESphericalNavResult::PendingBuild) return StepResult::Deferred;
    if (Nav.GetBuildStatus()!=ESphericalNavResult::Ready) return StepResult::Fault;
    if (!bGeometryInstalled)
    {
        TArray<FSphericalObstacleUpdate> Live;
        for (const auto& G:Installed->Geometry)
        {
            if (!G.Present) continue;
            if (!Resolve) return StepResult::Fault;
            FSphericalObstacleUpdate Out;
            const auto Result=Resolve(G.Key,Out);
            if (Result!=StepResult::Done) return Result;
            if (!Out.Source) return StepResult::Fault;
            Out.Entity=G.Key.entity; Out.Generation=G.Key.generation;
            Out.GeometryRevision=G.Key.geometryRevision; Out.PoseRevision=G.Key.poseRevision;
            Live.Add(MoveTemp(Out));
        }
        if (!Live.IsEmpty() && !Nav.ApplyGeometryInternal(Nav.Binding,Live)) return StepResult::Fault;
        for (const auto& G:Installed->Geometry)
            if (!G.Present)
            {
                auto& S=Nav.Obstacles.FindOrAdd(G.Key.entity);
                S.Generation=G.Key.generation; S.GeometryRevision=G.Key.geometryRevision; S.PoseRevision=G.Key.poseRevision;
            }
        for (const auto& Goal:Installed->Goals) Nav.RestoredGoals.Add(Goal.Entity,Goal);
        bGeometryInstalled=true;
        if (!Live.IsEmpty()) return StepResult::Deferred;
    }
    for (const auto& G:Installed->Geometry)
        if (G.Present && !Nav.MatchesObstacle(G.Key.entity,G.Key.generation,G.Key.geometryRevision,G.Key.poseRevision))
            return StepResult::Fault;
    if (ReadyEpoch && (Nav.Binding.Epoch!=ReadyEpoch || Nav.PublishedRevision!=ReadyRevision)) return StepResult::Fault;
    ReadyEpoch=Nav.Binding.Epoch; ReadyRevision=Nav.PublishedRevision;
    return StepResult::Done;
}

std::optional<ReadinessProof> FSphericalNavCheckpointParticipant::CaptureReadiness(const RestoreKey& K) const
{
    if (K!=Target || !ReadyEpoch || Nav.Binding.Epoch!=ReadyEpoch || Nav.PublishedRevision!=ReadyRevision || Nav.Binding.WorldGeneration!=K.recoveryGeneration ||
        Nav.GetBuildStatus()!=ESphericalNavResult::Ready) return std::nullopt;
    return ReadinessProof{K,GetVersion(),ReadyEpoch,true};
}
