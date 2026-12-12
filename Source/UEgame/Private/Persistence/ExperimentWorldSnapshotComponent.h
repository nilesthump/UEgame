#pragma once
#include "Components/ActorComponent.h"
#include "Persistence/ExperimentSnapshotCodec.h"
#include "ExperimentWorldSnapshotComponent.generated.h"

struct FCheckpointWorldInventory
{
    uint64 SpatialRevision{};
    TArray<experiment::checkpoint::DomainVersion> Domains;
    TArray<experiment::checkpoint::EntityVersion> Entities;
};

// Byte transport exists only at the codec boundary. Each domain keeps its
// native value and owns all capture, preflight, install and readiness decisions.
class FCheckpointDomainBinding
{
public:
    virtual ~FCheckpointDomainBinding() = default;
    virtual experiment::checkpoint::StepResult Freeze(const experiment::checkpoint::CaptureBarrier&,experiment::checkpoint::FreezeProof&) = 0;
    virtual bool Capture(const experiment::checkpoint::CheckpointManifest&,const experiment::checkpoint::FreezeProof&,TArray<uint8>&) const = 0;
    virtual void Release(const experiment::checkpoint::CaptureBarrier&,bool bAbandon) = 0;
    virtual bool Validate(const FCheckpointDomainSection&,const experiment::checkpoint::CheckpointManifest&,const experiment::checkpoint::RestoreKey&) const = 0;
    virtual experiment::checkpoint::StepResult Apply(unsigned,const FCheckpointDomainSection&,const experiment::checkpoint::CheckpointManifest&,const experiment::checkpoint::RestoreKey&) = 0;
    virtual std::optional<experiment::checkpoint::ReadinessProof> Readiness(const experiment::checkpoint::RestoreKey&) const = 0;
};

template<class Value> class TCheckpointDomainBinding final : public FCheckpointDomainBinding
{
    using Participant = experiment::checkpoint::CheckpointParticipant<Value>;
    using Encoder = bool(*)(const Value&,TArray<uint8>&);
    using Decoder = std::optional<Value>(*)(TConstArrayView<uint8>);
    using Barrier = experiment::checkpoint::CaptureBarrier;
    using Proof = experiment::checkpoint::FreezeProof;
    using Manifest = experiment::checkpoint::CheckpointManifest;
    using Key = experiment::checkpoint::RestoreKey;
    using Step = experiment::checkpoint::StepResult;
public:
    TCheckpointDomainBinding(UObject& Lifetime, Participant& InOwner, Encoder Write, Decoder Read,
        TFunction<void(const Barrier&)> Revoke)
        : Object(&Lifetime), Owner(InOwner), Encode(Write), Decode(Read), Abandon(MoveTemp(Revoke)) {}
    Step Freeze(const Barrier& B,Proof& P) override { return Object.IsValid() ? Owner.FreezeForCapture(B,P) : Step::Fault; }
    bool Capture(const Manifest& M,const Proof& P,TArray<uint8>& Bytes) const override
    {
        if (!Object.IsValid()) return false;
        const auto V = Owner.CaptureCheckpointValue(M,P);
        return V && Encode(*V,Bytes);
    }
    void Release(const Barrier& B,bool bAbandon) override
    {
        if (!Object.IsValid()) return;
        if (bAbandon && Abandon) Abandon(B);
        else Owner.ReleaseFreeze(B);
    }
    bool Validate(const FCheckpointDomainSection& D,const Manifest& M,const Key& K) const override
    {
        if (!Object.IsValid()) return false;
        const auto V = Decode(D.Data);
        return V && Owner.ValidateCheckpointValue(*V,M,K);
    }
    Step Apply(unsigned Stage,const FCheckpointDomainSection& D,const Manifest& M,const Key& K) override
    {
        if (!Object.IsValid()) return Step::Fault;
        if (Stage == 0) return Owner.CancelAndDrain(K);
        if (Stage == 2) return Owner.RebuildBindings(K);
        const auto V = Decode(D.Data);
        return V ? Owner.RestoreCheckpointValue(*V,M,K) : Step::Fault;
    }
    std::optional<experiment::checkpoint::ReadinessProof> Readiness(const Key& K) const override
    {
        return Object.IsValid() ? Owner.CaptureReadiness(K) : std::nullopt;
    }
private:
    TWeakObjectPtr<UObject> Object;
    Participant& Owner;
    Encoder Encode;
    Decoder Decode;
    TFunction<void(const Barrier&)> Abandon;
};

UCLASS()
class UExperimentWorldSnapshotComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    using InventoryResolver = TFunction<bool(experiment::ExperimentPhase,const FCheckpointEnvelope*,FCheckpointWorldInventory&)>;
    bool SetInventoryResolver(InventoryResolver Resolver);
    template<class Value>
    bool RegisterParticipant(experiment::checkpoint::Domain Id, UObject& Lifetime,
        experiment::checkpoint::CheckpointParticipant<Value>& Owner,
        bool(*Encode)(const Value&,TArray<uint8>&),std::optional<Value>(*Decode)(TConstArrayView<uint8>),
        TFunction<void(const experiment::checkpoint::CaptureBarrier&)> Abandon = {})
    {
        if (Barrier || RestoreSource || !Encode || !Decode || Owners.Contains(Id)) return false;
        Owners.Add(Id,MakeUnique<TCheckpointDomainBinding<Value>>(Lifetime,Owner,Encode,Decode,MoveTemp(Abandon)));
        return true;
    }
    experiment::checkpoint::StepResult TryFreezeBoundary(experiment::ExperimentPhase Phase,
        const experiment::checkpoint::CaptureBarrier& Request);
    bool CaptureWorld(FCheckpointEnvelope& Envelope) const;
    void ReleaseFreeze(bool bAbandon=false);
    bool PrepareRestore(TSharedPtr<const FCheckpointEnvelope> Source, const experiment::checkpoint::RestoreKey& Key,
        uint64 RevokedGeneration);
    experiment::checkpoint::StepResult ApplyNextRestoreStep();
    bool VerifyRestoredCut(bool bConfirmSavedProofs);
    void FinishRestore();
    void CancelForWorld();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    InventoryResolver Resolve;
    TMap<experiment::checkpoint::Domain,TUniquePtr<FCheckpointDomainBinding>> Owners;
    TOptional<experiment::checkpoint::CaptureBarrier> Barrier;
    experiment::ExperimentPhase CapturePhase{};
    FCheckpointWorldInventory Inventory;
    TArray<experiment::checkpoint::FreezeProof> Proofs;
    int32 FreezeStarted{};
    TSharedPtr<const FCheckpointEnvelope> RestoreSource;
    experiment::checkpoint::RestoreKey Target{};
    FCheckpointWorldInventory RestoreInventory;
    unsigned Stage{};
    int32 Cursor{};
    TArray<experiment::checkpoint::ReadinessProof> Readiness;
};
