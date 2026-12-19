#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "experiment/Session/ExperimentSession.h"
#include "Contracts/WorldReceipt.h"
#include "Audio/LocalAudioSettings.h"
#include "ExperimentSubsystem.generated.h"

class AExperimentWorldDirector;
class ABootstrapPlayerController;
class ULocalPlayer;

// Session outlives world actors; binding identity prevents late world callbacks.
UCLASS()
class UExperimentSubsystem final : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    const FLocalAudioSettings& GetAudioSettings() const { return AudioSettings; }
    bool ApplyAudioSettingsIntent(const ULocalPlayer* Player, const FLocalAudioSettings& Requested);
    DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAudioSettingsChanged, const FLocalAudioSettings&, bool);
    FOnAudioSettingsChanged OnAudioSettingsChanged;
    bool AllowsGameplay() const;
    experiment::RunId BindWorld(AExperimentWorldDirector* Director);
    void BindPlayerPresentation(ABootstrapPlayerController* Player);
    void UnbindWorld(AExperimentWorldDirector* Director);
    bool NotifyBootstrapReady(AExperimentWorldDirector* Director, experiment::RunId Run);
    bool IsCurrentBinding(const AExperimentWorldDirector* Director, experiment::RunId Run) const;
    TOptional<experiment::ExperimentViewProjection> View() const;
    std::optional<experiment::ExperimentSessionCheckpoint> CaptureSession(
        const AExperimentWorldDirector* Director, experiment::SessionCaptureKey Key) const;
    bool ValidateSessionRestore(const AExperimentWorldDirector* Director,
        const experiment::ExperimentSessionCheckpoint& Value, experiment::SessionRestoreKey Key) const;
    bool InstallSessionRestore(const AExperimentWorldDirector* Director,
        const experiment::ExperimentSessionCheckpoint& Value, experiment::SessionRestoreKey Key);
    experiment::ExperimentStepEffects ActivateSessionRestore(const AExperimentWorldDirector* Director,
        experiment::SessionRestoreKey CommittedAndReady);
    experiment::ExperimentStepEffects SubmitWorldReceipt(const AExperimentWorldDirector* Director,
        const experiment::WorldReceipt& Receipt);
    bool ConsumeWorldEffect(const AExperimentWorldDirector* Director, const experiment::ExperimentEffect& Effect);
    bool AdvanceBootstrapRescue(AExperimentWorldDirector* Director, experiment::RunId Run,
        experiment::ActionKind Kind = experiment::ActionKind::Sword);
    bool ObserveBootstrapAftermath(AExperimentWorldDirector* Director, experiment::RunId Run);
private:
    friend class AExperimentWorldDirector;
    bool ReportTownContent(AExperimentWorldDirector* Director, experiment::RunId Run, experiment::RevisitContentId Id, uint64 Generation);
    bool ReportSkipReady(AExperimentWorldDirector* Director, experiment::RunId Run, uint64 Token,
        experiment::SkipMilestone Milestone);
    bool ReportControlRestored(AExperimentWorldDirector* Director, experiment::RunId Run, uint64 Token);
    bool ApplySettlement(AExperimentWorldDirector* Director, const experiment::SettlementCompletedFact& Fact,
        const experiment::EncounterSnapshot& Snapshot);
    experiment::FactContext NextContext(experiment::RunId Run);
    uint64 NextSequence = 1;
    experiment::BatchId NextBatch = 1;
public:
    virtual void Deinitialize() override;
private:
    TUniquePtr<experiment::ExperimentSession> Session;
    FLocalAudioSettings AudioSettings;
    TWeakObjectPtr<AExperimentWorldDirector> BoundDirector;
    experiment::RunId NextRunId = 1;
};
