#include "Persistence/ExperimentWorldSnapshotComponent.h"

namespace
{
using namespace experiment::checkpoint;
template<class T> std::span<const T> Span(const TArray<T>& Values)
{
    return {Values.GetData(),static_cast<size_t>(Values.Num())};
}
CheckpointManifest Manifest(const CaptureBarrier& Barrier,const FCheckpointWorldInventory& Inventory)
{
    return {Barrier,Inventory.SpatialRevision,Span(Inventory.Domains),Span(Inventory.Entities)};
}
bool ValidInventory(const FCheckpointWorldInventory& V)
{
    if (!V.SpatialRevision || V.Domains.IsEmpty() || V.Domains.Num() > 9 || V.Entities.Num() > 65536) return false;
    uint32 Mask{};
    for (const auto& D : V.Domains)
    {
        const uint8 Id = static_cast<uint8>(D.domain);
        if (Id > static_cast<uint8>(Domain::Audio) || !D.schemaRevision || !D.configRevision || (Mask & (1u << Id))) return false;
        Mask |= (1u << Id);
    }
    TSet<TPair<uint64,uint64>> Seen;
    for (const auto& E : V.Entities)
    {
        const auto Id = MakeTuple(E.entity,E.generation);
        if (!E.entity || Seen.Contains(Id)) return false;
        Seen.Add(Id);
    }
    return true;
}
}

bool UExperimentWorldSnapshotComponent::SetInventoryResolver(InventoryResolver Resolver)
{
    if (Barrier || RestoreSource || !Resolver) return false;
    Resolve = MoveTemp(Resolver);
    return true;
}

StepResult UExperimentWorldSnapshotComponent::TryFreezeBoundary(experiment::ExperimentPhase Phase,const CaptureBarrier& Request)
{
    if (!Resolve || !Request.run || !Request.captureId || !Request.freezeToken ||
        !FMath::IsFinite(Request.logicalWorldSeconds) || Request.logicalWorldSeconds < 0) return StepResult::Fault;
    if (!Barrier)
    {
        FCheckpointWorldInventory Initial;
        if (!Resolve(Phase,nullptr,Initial) || !ValidInventory(Initial)) return StepResult::Fault;
        for (const auto& Version : Initial.Domains) if (!Owners.Contains(Version.domain)) return StepResult::Fault;
        Inventory = MoveTemp(Initial);
        Barrier = Request;
        CapturePhase = Phase;
    }
    if (*Barrier != Request || CapturePhase != Phase) return StepResult::Fault;
    while (Proofs.Num() < Inventory.Domains.Num())
    {
        const auto& D = Inventory.Domains[Proofs.Num()];
        FreezeProof Proof;
        FreezeStarted = Proofs.Num()+1;
        const auto Next = Owners.FindChecked(D.domain)->Freeze(Request,Proof);
        if (Next != StepResult::Done) return Next;
        if (!CanCapture(Manifest(Request,Inventory),Proof,D)) return StepResult::Fault;
        Proofs.Add(Proof);
    }
    return StepResult::Done;
}

bool UExperimentWorldSnapshotComponent::CaptureWorld(FCheckpointEnvelope& Envelope) const
{
    if (!Barrier || Envelope.Barrier != *Barrier || Envelope.Session.state.phase != CapturePhase ||
        Proofs.Num() != Inventory.Domains.Num()) return false;
    FCheckpointWorldInventory Final;
    const auto M = Manifest(*Barrier,Inventory);
    if (!Resolve(CapturePhase,nullptr,Final) || !ValidInventory(Final) ||
        !MatchesManifest(M,Final.SpatialRevision,Span(Final.Domains),Span(Final.Entities))) return false;
    TArray<FCheckpointDomainSection> Parts;
    for (int32 I = 0; I < Inventory.Domains.Num(); ++I)
    {
        const auto& D = Inventory.Domains[I];
        FCheckpointDomainSection Part{D,{}};
        if (!Owners.FindChecked(D.domain)->Capture(M,Proofs[I],Part.Data) || Part.Data.IsEmpty()) return false;
        Parts.Add(MoveTemp(Part));
    }
    Envelope.SpatialRevision = Inventory.SpatialRevision;
    Envelope.Entities = Inventory.Entities;
    Envelope.Domains = MoveTemp(Parts);
    return true;
}

void UExperimentWorldSnapshotComponent::ReleaseFreeze(bool bAbandon)
{
    if (Barrier)
        while (FreezeStarted > 0) Owners.FindChecked(Inventory.Domains[--FreezeStarted].domain)->Release(*Barrier,bAbandon);
    Barrier.Reset();
    Proofs.Reset();
    Inventory = {};
}

bool UExperimentWorldSnapshotComponent::PrepareRestore(TSharedPtr<const FCheckpointEnvelope> Source,const RestoreKey& Key,
    uint64 RevokedGeneration)
{
    if (RestoreSource || Barrier || !Source || !Resolve) return false;
    FCheckpointWorldInventory Saved, Expected;
    Saved.SpatialRevision = Source->SpatialRevision;
    Saved.Entities = Source->Entities;
    for (const auto& D : Source->Domains) Saved.Domains.Add(D.Version);
    const auto M = Manifest(Source->Barrier,Saved);
    if (!ValidInventory(Saved) || !CanRestoreWorld(M,Key,RevokedGeneration,Source->Session.state.phase) ||
        !Resolve(Source->Session.state.phase,Source.Get(),Expected) || !ValidInventory(Expected) ||
        !MatchesManifest(M,Expected.SpatialRevision,Span(Expected.Domains),Span(Expected.Entities))) return false;
    // Restore in the dependency order defined by the live layout, independent of wire ordering.
    for (const auto& D : Expected.Domains)
    {
        const auto* Owner = Owners.Find(D.domain);
        const auto* Section = Source->Domains.FindByPredicate([&](const auto& S){ return S.Version.domain == D.domain; });
        if (!Owner || !Section || !(*Owner)->Validate(*Section,M,Key)) return false;
    }
    RestoreSource = MoveTemp(Source);
    RestoreInventory = MoveTemp(Expected);
    Target = Key;
    Stage = 0;
    Cursor = 0;
    Readiness.Reset();
    return true;
}

StepResult UExperimentWorldSnapshotComponent::ApplyNextRestoreStep()
{
    if (!RestoreSource) return StepResult::Fault;
    if (Stage >= 3) return StepResult::Done;
    const auto& D = RestoreInventory.Domains[Cursor];
    const auto* S = RestoreSource->Domains.FindByPredicate([&](const auto& Part){return Part.Version.domain == D.domain;});
    if (!S) return StepResult::Fault;
    const auto Result = Owners.FindChecked(D.domain)->Apply(Stage,*S,Manifest(RestoreSource->Barrier,RestoreInventory),Target);
    if (Result != StepResult::Done) return Result;
    if (++Cursor == RestoreInventory.Domains.Num()) { Cursor = 0; ++Stage; }
    return Stage == 3 ? StepResult::Done : StepResult::Deferred;
}

bool UExperimentWorldSnapshotComponent::VerifyRestoredCut(bool bConfirmSavedProofs)
{
    if (!RestoreSource || Stage != 3 ||
        (bConfirmSavedProofs && Readiness.Num() != RestoreInventory.Domains.Num())) return false;
    TArray<ReadinessProof> Current;
    for (const auto& D : RestoreInventory.Domains)
    {
        const auto Fresh = Owners.FindChecked(D.domain)->Readiness(Target);
        if (!Fresh) return false;
        const auto& Proof = bConfirmSavedProofs ? Readiness[Current.Num()] : *Fresh;
        if (!MatchesReadiness(*Fresh,Target,D,Fresh->rebuildSerial) ||
            !MatchesReadiness(Proof,Target,D,Fresh->rebuildSerial)) return false;
        Current.Add(*Fresh);
    }
    Readiness = MoveTemp(Current);
    return true;
}

void UExperimentWorldSnapshotComponent::FinishRestore()
{
    RestoreSource.Reset();
    RestoreInventory = {};
    Target = {};
    Stage = 0; Cursor = 0;
    Readiness.Reset();
}
void UExperimentWorldSnapshotComponent::CancelForWorld()
{
    ReleaseFreeze(true); FinishRestore(); Owners.Empty(); Resolve = {};
}
void UExperimentWorldSnapshotComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    CancelForWorld();
    Super::EndPlay(Reason);
}
