#pragma once

#include "Contracts/CheckpointParticipant.h"
#include "Revisit/RevisitLayoutComponent.h"

class URevisitNarrativeComponent;
class URevisitPresentationComponent;
struct FCheckpointEnvelope;
struct FCheckpointWorldInventory;

struct FRevisitCheckpointValue
{
    FRevisitLayoutJob Layout;
    uint64 Capture{}, Spatial{}, Content{}, NextGeneration{}, Approach{};
    double RetryRemaining{};
    uint8 Met{}, NearCrowd{}, InterruptedSlot{}; // 0=idle, otherwise slot+1
    bool operator==(const FRevisitCheckpointValue&) const = default;
    bool IsWellFormed() const;
    static bool Encode(const FRevisitCheckpointValue&, TArray<uint8>&);
    static std::optional<FRevisitCheckpointValue> Decode(TConstArrayView<uint8>);
};

class FRevisitCheckpointParticipant final : public experiment::checkpoint::CheckpointParticipant<FRevisitCheckpointValue>
{
    using Step = experiment::checkpoint::StepResult;
    using Barrier = experiment::checkpoint::CaptureBarrier;
    using Manifest = experiment::checkpoint::CheckpointManifest;
    using Proof = experiment::checkpoint::FreezeProof;
    using Key = experiment::checkpoint::RestoreKey;
public:
    explicit FRevisitCheckpointParticipant(URevisitNarrativeComponent& InOwner) : Owner(InOwner) {}
    bool Configure(uint64 Run, uint64 Recovery, ASphericalWorldRoot& Root, URevisitConfig& Config,
        URevisitLayoutComponent& Layout, URevisitPresentationComponent& Presenter);
    bool AppendInventory(experiment::ExperimentPhase Phase, const FCheckpointEnvelope* Saved,
        FCheckpointWorldInventory& Out) const;
    experiment::checkpoint::DomainVersion GetVersion() const;
    bool IsFrozen() const { return Frozen.has_value(); }
    void OnNarrativeBound();
    Step FreezeForCapture(const Barrier&, Proof&) override;
    std::optional<FRevisitCheckpointValue> CaptureCheckpointValue(const Manifest&, const Proof&) const override;
    void ReleaseFreeze(const Barrier&) noexcept override;
    void AbandonFreeze(const Barrier&) noexcept;
    bool ValidateCheckpointValue(const FRevisitCheckpointValue&, const Manifest&, const Key&) const override;
    Step CancelAndDrain(const Key&) override;
    Step RestoreCheckpointValue(const FRevisitCheckpointValue&, const Manifest&, const Key&) override;
    Step RebuildBindings(const Key&) override;
    std::optional<experiment::checkpoint::ReadinessProof> CaptureReadiness(const Key&) const override;
private:
    URevisitNarrativeComponent& Owner;
    TWeakObjectPtr<ASphericalWorldRoot> Root;
    TWeakObjectPtr<URevisitConfig> Config;
    TWeakObjectPtr<URevisitLayoutComponent> Layout;
    TWeakObjectPtr<URevisitPresentationComponent> Presenter;
    uint64 Run{}, Generation{}, Ready{};
    std::optional<Barrier> Frozen;
    std::optional<Key> Target;
    std::optional<FRevisitCheckpointValue> Installed;
    bool bPendingCursor{};
};
