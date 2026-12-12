#include "World/Spherical/SphericalCheckpointParticipant.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalWorldConfig.h"

using namespace experiment::checkpoint;

void FSphericalCheckpointParticipant::BindRun(uint64 InRun,uint64 InGeneration)
{
    if (InRun==Run) return;
    Frozen.reset();
    Operation.reset();
    Run=InRun;
    Generation=InGeneration;
    bInstalled=bRebuilt=false;
}
DomainVersion FSphericalCheckpointParticipant::GetVersion() const
{
    return {Domain::Spherical,1,Root.GetSpatialRevision(),1};
}
StepResult FSphericalCheckpointParticipant::FreezeForCapture(const CaptureBarrier& B,FreezeProof& Proof)
{
    if (!Run || B.run!=Run || B.recoveryGeneration!=Generation || !Root.GetResolvedFrame() ||
        !B.captureId || !B.freezeToken || !std::isfinite(B.logicalWorldSeconds) || B.logicalWorldSeconds<0 ||
        (Operation && !bRebuilt)) return StepResult::Fault;
    if (Frozen && *Frozen!=B) return StepResult::Deferred;
    if (!Frozen)
    {
        if (CaptureSerial == MAX_uint64) return StepResult::Fault;
        ++CaptureSerial;
    }
    Frozen=B;
    Proof={B,GetVersion(),true,true,true};
    return StepResult::Done;
}
std::optional<FSphericalCheckpointValue> FSphericalCheckpointParticipant::CaptureCheckpointValue(
    const CheckpointManifest& M,const FreezeProof& Proof) const
{
    const auto* Frame=Root.GetResolvedFrame();
    if (!Frame || Frozen!=Proof.barrier || M.spatialRevision!=Root.GetSpatialRevision() ||
        !CanCapture(M,Proof,GetVersion())) return std::nullopt;
    return FSphericalCheckpointValue{Root.GetBoundConfigPath(),M.spatialRevision,*Frame};
}
void FSphericalCheckpointParticipant::ReleaseFreeze(const CaptureBarrier& B) noexcept
{
    if (Frozen==B) Frozen.reset();
}
bool FSphericalCheckpointParticipant::ValidateCheckpointValue(const FSphericalCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K) const
{
    const auto* Frame=Root.GetResolvedFrame();
    return Frame && Run && K.run==Run && M.barrier.run==Run && M.barrier.captureId && K.sourceCaptureId==M.barrier.captureId &&
        K.restoreId && K.continuationId && K.recoveryGeneration>M.barrier.recoveryGeneration &&
        (Operation==K || K.recoveryGeneration>Generation) && M.spatialRevision==Root.GetSpatialRevision() &&
        V.SpatialRevision==M.spatialRevision && V.Frame==*Frame && V.ConfigPath==Root.GetBoundConfigPath() &&
        std::count(M.versions.begin(),M.versions.end(),GetVersion())==1 &&
        std::count_if(M.versions.begin(),M.versions.end(),[](const auto& D){ return D.domain==Domain::Spherical; })==1;
}
StepResult FSphericalCheckpointParticipant::CancelAndDrain(const RestoreKey& K)
{
    if (Operation==K) return StepResult::Done;
    if (!Run || Run!=K.run || K.recoveryGeneration<=Generation || !K.sourceCaptureId ||
        !K.restoreId || !K.continuationId || !Root.GetResolvedFrame()) return StepResult::Fault;
    Generation=K.recoveryGeneration;
    Operation=K;
    Frozen.reset();
    bInstalled=bRebuilt=false;
    return StepResult::Done;
}
StepResult FSphericalCheckpointParticipant::RestoreCheckpointValue(const FSphericalCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K)
{
    if (Operation!=K || !ValidateCheckpointValue(V,M,K)) return StepResult::Fault;
    bInstalled=true;
    return StepResult::Done;
}
StepResult FSphericalCheckpointParticipant::RebuildBindings(const RestoreKey& K)
{
    if (Operation!=K || !bInstalled || !Root.GetResolvedFrame()) return StepResult::Fault;
    if (!bRebuilt) { ++RebuildSerial; bRebuilt=true; }
    return StepResult::Done;
}
std::optional<ReadinessProof> FSphericalCheckpointParticipant::CaptureReadiness(const RestoreKey& K) const
{
    if (Operation!=K || !bRebuilt || !Root.GetResolvedFrame()) return std::nullopt;
    return ReadinessProof{K,GetVersion(),RebuildSerial,true};
}
