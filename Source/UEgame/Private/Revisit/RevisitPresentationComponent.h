#pragma once

#include "Components/ActorComponent.h"
#include "Contracts/CheckpointParticipant.h"
#include "UI/Revisit/RevisitWidgets.h"
#include "RevisitPresentationComponent.generated.h"

class UExperimentAudioConfig;
class URevisitVoiceComponent;
class URevisitConfig;

struct FRevisitPresentationSample
{
    experiment::media::SubtitleEvidence Text;
    std::optional<experiment::media::VoiceEvidence> Voice;
    experiment::ExperimentMoment Occurred;
};

UCLASS()
class URevisitPresentationComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    URevisitPresentationComponent();
    bool BeginCover(uint64 Token, uint64 Generation);
    bool IsCovered(uint64 Token, uint64 Generation) const;
    bool BeginReveal(uint64 Token, uint64 Generation);
    bool IsRevealed(uint64 Token, uint64 Generation) const;
    bool ValidateLayout(const URevisitConfig& Config, experiment::RescueMethod Branch) const;
    uint64 CaptureViewportGeneration();
    bool PresentSegment(experiment::media::MediaJob& Job, const FRevisitLine& Line,
        const UExperimentAudioConfig* AudioConfig);
    std::optional<FRevisitPresentationSample> CapturePresentationSample();
    void CancelPresentation();
    void CancelSegment();
    experiment::checkpoint::StepResult FreezeForSave(uint64 Token);
    void ReleaseSave(uint64 Token);
    double MediaSeconds() const;
    bool HasSegment() const { return Key.has_value(); }
#if WITH_DEV_AUTOMATION_TESTS
    bool ShowDisplayForInspection(const FRevisitLine& Line);
    bool IsDisplayPainted() const;
#endif
protected:
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY(Transient) TObjectPtr<UTimeSkipWidget> Cover;
    UPROPERTY(Transient) TObjectPtr<URevisitDialogueWidget> Subtitle;
    UPROPERTY(Transient) TObjectPtr<URevisitDialogueWidget> Display;
    TWeakObjectPtr<URevisitVoiceComponent> Speaker;
    uint64 SkipToken{}, TransitionGeneration{}, ViewportGeneration{};
    FRevisitViewport View, TransitionView;
    bool bRevealing{}, bStarted{};
    double CoveredSince{}, OfferedAt{}, FrozenAt{}, FrozenDuration{};
    float Fade{};
    uint64 FreezeToken{}, LastFrozenPaint{}, PriorReadInterval{};
    std::optional<experiment::media::RevisitPlaybackKey> Key;
    std::optional<experiment::media::VoiceNoticeCursor> Notices;
    std::optional<experiment::media::VoiceEvidence> Voice;
    experiment::RevisitReadWindow Read;
    void DrainVoice();
    URevisitDialogueWidget* ShowLine(const FRevisitLine& Line, bool bCard);
};
