#include "Revisit/RevisitCheckpointParticipant.h"
#include "Revisit/RevisitConfig.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"

using namespace experiment::checkpoint;

namespace
{
EntityVersion Participant(uint64 Entity, uint64 Generation)
{
    return {Entity,Generation,EntityState::Present,false};
}

bool HasRevisitObstacles(const FRevisitLayoutJob& Job, const AActor* Owner, const FCheckpointEnvelope* Saved)
{
    const uint64 Revision = Job.Revision;
    if (Saved)
    {
        const auto* Section = Saved->Domains.FindByPredicate([](const auto& Item) {
            return Item.Version.domain == Domain::Navigation;
        });
        if (!Section) return false;
        const auto Nav = FSphericalNavCheckpointValue::Decode(Section->Data);
        if (!Nav || Nav->SpatialRevision != Saved->SpatialRevision) return false;
        for (const uint64 Entity : {Job.TeacherEntity,Job.CrowdEntity})
            if (!Nav->Geometry.Contains(FSphericalNavObstacleValue{{Entity,Revision,Revision,Revision},true}))
                return false;
        return true;
    }
    const auto* Director = Cast<AExperimentWorldDirector>(Owner);
    const auto* Nav = Director ? Director->GetWorldNavigation() : nullptr;
    return Nav && Nav->MatchesObstacle(Job.TeacherEntity,Revision,Revision,Revision) &&
        Nav->MatchesObstacle(Job.CrowdEntity,Revision,Revision,Revision);
}

bool HasParticipants(const CheckpointManifest& M, const FRevisitLayoutJob& Job)
{
    for (const auto Entity : {Job.TeacherEntity,Job.CrowdEntity})
    {
        if (std::count(M.entities.begin(),M.entities.end(),Participant(Entity,Job.Revision)) != 1 ||
            std::count_if(M.entities.begin(),M.entities.end(),[&](const auto& Item) {
                return Item.entity == Entity && Item.state == EntityState::Present;
            }) != 1) return false;
    }
    return true;
}
}

bool FRevisitCheckpointParticipant::Configure(uint64 InRun,uint64 Recovery,ASphericalWorldRoot& InRoot,
    URevisitConfig& InConfig,URevisitLayoutComponent& InLayout,URevisitPresentationComponent& InPresenter)
{
    if (!InRun || Frozen || !InConfig.ValidateContentSet() || InLayout.GetOwner() != Owner.GetOwner() ||
        InPresenter.GetOwner() != Owner.GetOwner() || InRoot.GetWorld() != Owner.GetWorld()) return false;
    if (Run == InRun)
    {
        if (Root.Get() != &InRoot || Layout.Get() != &InLayout || Presenter.Get() != &InPresenter ||
            Config.Get() != &InConfig || Recovery < Generation) return false;
        if (Recovery == Generation) return true;
        // Restoring a pre-town cut has no Revisit section to drive CancelAndDrain.
        if ((Target && !Ready) || Owner.BoundRun || InLayout.GetContent() || InPresenter.HasSegment()) return false;
    }
    Run = InRun;
    Generation = Recovery;
    Root = &InRoot;
    Config = &InConfig;
    Layout = &InLayout;
    Presenter = &InPresenter;
    Ready = 0;
    Target.reset();
    Installed.reset();
    bPendingCursor = false;
    return true;
}

DomainVersion FRevisitCheckpointParticipant::GetVersion() const
{
    return {Domain::Revisit,1,Config.IsValid() ? Config->ContentRevision() : 0,1};
}

bool FRevisitCheckpointParticipant::AppendInventory(experiment::ExperimentPhase Phase,
    const FCheckpointEnvelope* Saved,FCheckpointWorldInventory& Out) const
{
    using E = experiment::ExperimentPhase;
    if (Phase != E::Revisit && Phase != E::TimeSkip && Phase != E::Ended) return true;
    FRevisitLayoutJob Job;
    if (Saved)
    {
        const auto* Part = Saved->Domains.FindByPredicate([](const auto& Item) {
            return Item.Version.domain == Domain::Revisit;
        });
        if (!Part) return Phase != E::Revisit;
        const auto Value = FRevisitCheckpointValue::Decode(Part->Data);
        const auto& Result = Saved->Session.state.rescueResult;
        if (!Value || !Result || !Result->succeeded || Result->method != Value->Layout.Branch ||
            Value->NextGeneration <= Saved->Session.lastPlaybackGeneration ||
            Saved->Session.state.phase != Phase) return false;
        Job = Value->Layout;
    }
    else
    {
        const auto* Scene = Layout.IsValid() ? Layout->CapturePreparedLayout() : nullptr;
        if (!Scene) return Phase != E::Revisit;
        Job = Scene->Job;
    }
    if (!Job.Token || !Run || Job.Run != Run || !Config.IsValid()) return false;
    // TimeSkip may legitimately be captured while the combined build is pending.
    if (Phase == E::Revisit && !HasRevisitObstacles(Job,Owner.GetOwner(),Saved)) return false;
    Out.Domains.Add(GetVersion());
    Out.Entities.Add(Participant(Job.TeacherEntity,Job.Revision));
    Out.Entities.Add(Participant(Job.CrowdEntity,Job.Revision));
    return true;
}

StepResult FRevisitCheckpointParticipant::FreezeForCapture(const CaptureBarrier& B,FreezeProof& P)
{
    const auto* Scene = Layout.IsValid() ? Layout->CapturePreparedLayout() : nullptr;
    if (!Run || !Scene || Scene->Job.Run != Run || B.run != Run || B.recoveryGeneration != Generation ||
        Scene->Job.Recovery != Generation || !B.captureId || !B.freezeToken || !Config.IsValid() ||
        !Presenter.IsValid() || (Frozen && *Frozen != B) || (Target && !Ready) ||
        Layout->GetContent() != Config.Get()) return StepResult::Fault;
    if (Owner.bAdvancing) return StepResult::Deferred;
    Frozen = B;
    const auto Status = Presenter->FreezeForSave(B.freezeToken);
    if (Status != StepResult::Done) return Status;
    P = {B,GetVersion(),true,true,true};
    return StepResult::Done;
}

std::optional<FRevisitCheckpointValue> FRevisitCheckpointParticipant::CaptureCheckpointValue(
    const CheckpointManifest& M,const FreezeProof& P) const
{
    const auto* Scene = Layout.IsValid() ? Layout->CapturePreparedLayout() : nullptr;
    if (!Scene || !Presenter.IsValid() || !Frozen || *Frozen != P.barrier || !CanCapture(M,P,GetVersion()) ||
        Scene->SpatialRevision != M.spatialRevision || !HasParticipants(M,Scene->Job) ||
        Owner.LastGeneration >= MAX_uint64-1) return {};
    const auto& Cursor = Owner.Cursor;
    FRevisitCheckpointValue V{Scene->Job,M.barrier.captureId,M.spatialRevision,Scene->ContentRevision,
        Owner.LastGeneration+1,Cursor.approachGeneration,FMath::Max(0.,Cursor.retryAt-Presenter->MediaSeconds()),
        uint8(Cursor.metTeacher),uint8(Cursor.nearCrowd),uint8(Owner.Active ? int(Owner.Active->slot)+1 : 0)};
    if (bPendingCursor && Installed)
    {
        // B12 captures its continuation before reopening the player and narrative.
        // Preserve the frozen logical cursor only, never the old world or playback key.
        V.Approach = Installed->Approach;
        V.Met = Installed->Met;
        V.NearCrowd = Installed->NearCrowd;
        V.RetryRemaining = Installed->RetryRemaining;
        V.InterruptedSlot = Installed->InterruptedSlot;
    }
    if (!V.IsWellFormed()) return {};
    return V;
}

void FRevisitCheckpointParticipant::ReleaseFreeze(const CaptureBarrier& B) noexcept
{
    if (!Frozen || *Frozen != B) return;
    if (Presenter.IsValid()) Presenter->ReleaseSave(B.freezeToken);
    Frozen.reset();
}

void FRevisitCheckpointParticipant::AbandonFreeze(const CaptureBarrier& B) noexcept
{
    if (!Frozen || *Frozen != B) return;
    ReleaseFreeze(B);
    Owner.CancelCurrent();
}

bool FRevisitCheckpointParticipant::ValidateCheckpointValue(const FRevisitCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K) const
{
    const auto Version = GetVersion();
    return Run && Config.IsValid() && Layout.IsValid() && Presenter.IsValid() && Root.IsValid() &&
        V.IsWellFormed() && V.Layout.Token && M.barrier.run == Run && K.run == Run && V.Layout.Run == Run &&
        K.sourceCaptureId == V.Capture && V.Capture == M.barrier.captureId && K.restoreId && K.continuationId &&
        V.Layout.Recovery == M.barrier.recoveryGeneration && K.recoveryGeneration > V.Layout.Recovery &&
        (Target == K || K.recoveryGeneration > Generation) && M.spatialRevision == V.Spatial &&
        V.Spatial == Root->GetSpatialRevision() && V.Content == Version.configRevision &&
        Config->ValidateContentSet() && V.RetryRemaining <= Config->NudgeRetrySeconds &&
        std::count(M.versions.begin(),M.versions.end(),Version) == 1 &&
        std::count_if(M.versions.begin(),M.versions.end(),[](const auto& Part) {
            return Part.domain == Domain::Revisit;
        }) == 1 && HasParticipants(M,V.Layout);
}

StepResult FRevisitCheckpointParticipant::CancelAndDrain(const RestoreKey& K)
{
    if (Target == K) return StepResult::Done;
    if (!Run || K.run != Run || !K.sourceCaptureId || !K.restoreId || !K.continuationId ||
        K.recoveryGeneration <= Generation || !Layout.IsValid() || !Presenter.IsValid() ||
        !Config.IsValid() || !Root.IsValid() || Frozen) return StepResult::Fault;
    if (Owner.bAdvancing) return StepResult::Deferred;
    Owner.ResetNarrative();
    Layout->ResetLayout();
    Target = K;
    Generation = K.recoveryGeneration;
    Installed.reset();
    Ready = 0;
    bPendingCursor = false;
    return StepResult::Done;
}

StepResult FRevisitCheckpointParticipant::RestoreCheckpointValue(const FRevisitCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K)
{
    if (Target != K || !ValidateCheckpointValue(V,M,K) || (Installed && *Installed != V))
        return StepResult::Fault;
    Installed = V;
    return StepResult::Done;
}

StepResult FRevisitCheckpointParticipant::RebuildBindings(const RestoreKey& K)
{
    if (Target != K || !Installed || !Layout.IsValid() || !Root.IsValid() || !Presenter.IsValid() ||
        !Config.IsValid()) return StepResult::Fault;
    auto Job = Installed->Layout;
    Job.Recovery = K.recoveryGeneration;
    if (!Root->GetResolvedFrameForRun(K.run,K.recoveryGeneration,Installed->Spatial)) return StepResult::Deferred;
    if (!Layout->PrepareLayout(Job,*Root.Get(),*Config.Get())) return StepResult::Fault;
    if (!Ready)
    {
        Ready = Generation;
        bPendingCursor = true;
        Owner.LastGeneration = FMath::Max(Owner.LastGeneration,Installed->NextGeneration-1);
    }
    return StepResult::Done;
}

std::optional<ReadinessProof> FRevisitCheckpointParticipant::CaptureReadiness(const RestoreKey& K) const
{
    if (Target != K || !Ready || !Installed || !Layout.IsValid() || !Config.IsValid() ||
        !Presenter.IsValid() || Presenter->HasSegment() || !Layout->ValidateBindings()) return {};
    auto Job = Installed->Layout;
    Job.Recovery = Generation;
    if (Layout->CapturePreparedLayout()->Job != Job || !Presenter->ValidateLayout(*Config.Get(),Job.Branch)) return {};
    return ReadinessProof{K,GetVersion(),Ready,true};
}

void FRevisitCheckpointParticipant::OnNarrativeBound()
{
    if (!bPendingCursor || !Installed || !Presenter.IsValid() || Owner.BoundRun != Run ||
        Owner.BoundRecovery != Generation || Owner.BoundEpoch != Installed->Layout.Epoch ||
        Owner.BoundRevision != Installed->Layout.Revision) return;
    // Re-evaluate unfinished key content using the fresh scene and Session bits.
    // A missed optional nudge must not be replayed after a load.
    Owner.Cursor = {Installed->Approach,Installed->Met != 0,Installed->NearCrowd != 0,
        Presenter->MediaSeconds()+Installed->RetryRemaining};
    bPendingCursor = false;
}
