#pragma once

#include "Components/ActorComponent.h"
#include "Revisit/RevisitCheckpointParticipant.h"
#include "experiment/Revisit/RevisitRules.h"
#include "RevisitNarrativeComponent.generated.h"

class UExperimentAudioConfig;
class URevisitLayoutComponent;
class URevisitPresentationComponent;
class UExperimentSubsystem;
struct FRevisitPresentationSample;

UCLASS()
class URevisitNarrativeComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    using FDelivery = TFunction<void(const experiment::media::MediaJob&,experiment::ExperimentMoment)>;
    bool BindRevisit(URevisitLayoutComponent& Prepared, URevisitPresentationComponent& Presenter,
        UExperimentAudioConfig* Config, FDelivery OnDelivered);
    FRevisitCheckpointParticipant& GetCheckpointParticipant() { return Checkpoint; }
    void AdvanceNarrative();
    void CancelCurrent();
    void ResetNarrative();
    const experiment::RevisitSegment* CurrentSegment() const { return Active ? &*Active : nullptr; }
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class FRevisitCheckpointParticipant;
    FRevisitCheckpointParticipant Checkpoint{*this};
    TWeakObjectPtr<URevisitLayoutComponent> Layout;
    TWeakObjectPtr<URevisitPresentationComponent> Presentation;
    TWeakObjectPtr<UExperimentSubsystem> Host;
    UPROPERTY(Transient) TObjectPtr<UExperimentAudioConfig> Audio;
    FDelivery Delivered;
    std::optional<experiment::RevisitSegment> Active;
    experiment::RevisitInteractionCursor Cursor;
    uint64 LastGeneration{}, BoundRun{}, BoundEpoch{}, BoundRecovery{}, BoundRevision{};
    bool bAdvancing{};
    bool BeginLine(const experiment::RevisitSample& World, experiment::RevisitSlot Slot,
        experiment::media::DeliveryMode Mode);
    void AcceptReceipt(const experiment::RevisitSample& World, const FRevisitPresentationSample& Sample);
};
