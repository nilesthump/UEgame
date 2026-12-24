#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "experiment/Session/ExperimentSession.h"
#include "BootstrapTextPreview.h"
#include "ExperimentWorldDirector.generated.h"
class ABootstrapMarker;
class UTextRenderComponent;
class UExperimentSubsystem;
class AExperimentCharacter;
class UExperimentPlayerConfig;
class USphericalNavigationComponent;
class USphericalNavigationConfig;
class URevisitVoiceComponent;
class URevisitLayoutComponent;
class URevisitNarrativeComponent;
class URevisitPresentationComponent;
class URevisitConfig;
class UExperimentCombatWorldComponent;
class UEncounterBehaviorComponent;
class UGoblinConfig;
class UTreeWorldComponent;
class UTreeGeometryConfig;
class UEnvironmentConfig;
class UEnvironmentWorldComponent;
class UEnvironmentPresentationComponent;
class UEnvironmentTransitionComponent;
struct FCombatWorldBindings;
class UExperimentCombatConfig;
class UExperimentAudioWorldComponent;
class UExperimentAudioConfig;
class ASphericalWorldRoot;
class USphericalWorldConfig;
class UExperimentWorldSnapshotComponent;
class UExperimentRecoveryWidget;
class SWidget;
class SBootstrapTransitionCover;
class SBootstrapDialogueText;

// The normal map owns gameplay and recovery. B01 markers are opt-in fixtures.
UCLASS()
class AExperimentWorldDirector final : public AActor
{
    GENERATED_BODY()
public:
    AExperimentWorldDirector();
    bool IsBootstrapAssembled() const;
    bool HasObservableAftermath() const;
    URevisitVoiceComponent* GetVoiceComponent() const { return VoiceComponent; }
    UExperimentCombatWorldComponent* GetCombatWorld() const { return CombatWorld; }
    UEncounterBehaviorComponent* GetEncounter() const { return Encounter; }
    UTreeWorldComponent* GetForest() const { return Forest; }
    UEnvironmentWorldComponent* GetEnvironment() const { return Environment; }
    bool BindRescueCombat(FCombatWorldBindings In);
    URevisitLayoutComponent* GetRevisitLayout() const { return RevisitLayout; }
    URevisitNarrativeComponent* GetNarrative() const { return Narrative; }
    URevisitPresentationComponent* GetPresentation() const { return Presentation; }
    URevisitConfig* GetRevisitContent() const { return RevisitContent; }
    UExperimentAudioWorldComponent* GetWorldAudio() const { return WorldAudio; }
    ASphericalWorldRoot* GetSpatialRoot() const;
    USphericalNavigationComponent* GetWorldNavigation() const { return WorldNavigation; }
    USphericalWorldConfig* LoadSpatialConfig() const;
    UExperimentWorldSnapshotComponent* GetSnapshotComponent() const { return Snapshot; }
    experiment::EncounterSnapshot SampleBootstrapEncounter(experiment::RunId Run, experiment::BatchId Batch) const;

    void ObserveBootstrapAftermath();
    int32 GetConsumedRainEvents() const { return ConsumedRainEvents; }
    double GetOldEraSeconds() const { return OldEraSeconds; }
    bool IsTownCovered() const;
    bool CanAdvanceUnderCover(uint64 Generation) const;
    FString GetActiveTownTextId() const;
    virtual void Tick(float DeltaSeconds) override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    enum class ETransitionStep { Idle, FadeOut, Covered, PrepareTown, FadeIn, Restoring, Complete };
    ETransitionStep TransitionStep = ETransitionStep::Idle;
    uint64 SkipToken = 0;
    int32 ConsumedRainEvents = 0;
    double OldEraSeconds = 0;
    float CoverOpacity = 0;
    TSharedPtr<SBootstrapTransitionCover> TransitionCover;
    void AdvanceOldEra(double Until);
    bool BeginBootstrapSkip(uint64 Token);
    bool PrepareTown();
    bool IsTownReady() const;
    bool RevealReadyTown(float DeltaSeconds);
    UPROPERTY() TArray<TObjectPtr<ABootstrapMarker>> TownMarkers;
    bool RestoreTownInput();
    struct FTownRoute
    {
        experiment::RescueMethod Method;
        experiment::RevisitContentId Crowd, Teacher;
        const TCHAR* SceneSuffix;
        const TCHAR* TeacherLabel;
        const TCHAR* StudentsLabel;
    };
    const FTownRoute* TownRoute = nullptr;
    bool bTownDialogueChecked = false;
    FBootstrapTextEntry CrowdLine, TeacherLine;
    TSharedPtr<SWidget> DialoguePanel;
    TSharedPtr<SBootstrapDialogueText> DialogueText;
    uint64 DialogueGeneration = 0;
    bool bTeacherSpeaking = false;
    bool LoadTownDialogue();
    void UpdateTownDialogue();
    bool IsTownSpeakerEligible(bool bTeacher) const;
    void ShowTownDialogue(bool bTeacher);
    void RemoveTownDialogue();
    void MoveTownLeft();
    void MoveTownRight();
    void MoveInTown(float Distance);
    void RemoveTransitionCover();
    void SpotOrStrike();
    void CastAtThreat();
    void AdvanceBootstrapRescue(experiment::ActionKind Kind);
    ABootstrapMarker* NextRescueThreat() const;
    bool bRescueFixture = false;
    bool bEncounterFixture = false;
    TWeakObjectPtr<UInputComponent> BootstrapInput;
    bool HasReadyEncounterMarkers() const;
    void TryStartBootstrap();
    void ShowBootstrapTextPreview();
    TSharedPtr<SWidget> TextPreview;
    friend class UExperimentSubsystem;
    void CreateSpatialWorld();
    void ReleaseSpatialWorld();
    bool UsesPlayerPawn() const;
    bool UsesEncounter() const { return UsesPlayerPawn() && !bIsolatedPlayer; }
    bool bIsolatedPlayer = false;
    void RefreshEncounter();
    void ObserveEncounter();
    void ReleaseEncounter();
    bool BindTownCombat();
    bool BindTownDialogue();
    bool BeginEraChange(const experiment::ExperimentEffect& Effect);
    void AdvanceEraChange();
    bool StartSettlement();
    bool PlaceTown();
    bool HasTownControlBindings() const;
    bool bResumeEra=false, bSettlementStarted=false, bLayoutPublished=false;
    bool bEnvironmentReported=false, bTownReported=false;
    uint64 SkipGeneration=0, PlacementFrame=0;
    bool bAftermathPending = false;
    bool PrepareLandscape(uint64 Run,uint64 Recovery);
    bool bLandscapeStarted=false, bLandscapeFailed=false;
    bool UpdateLandscape();
    void ReleaseLandscape();
    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<UTreeGeometryConfig> TreeConfig;
    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<UEnvironmentConfig> EnvironmentConfig;
    UPROPERTY() TObjectPtr<UTreeWorldComponent> Forest;
    UPROPERTY() TObjectPtr<UEnvironmentWorldComponent> Environment;
    UPROPERTY() TObjectPtr<UEnvironmentPresentationComponent> Weather;
    UPROPERTY() TObjectPtr<UEnvironmentTransitionComponent> Era;
    void RefreshPlayerAssembly();
    void ReleasePlayerAssembly();
    TWeakObjectPtr<AExperimentCharacter> PlayerCharacter;
    UPROPERTY(Transient) TObjectPtr<UExperimentPlayerConfig> PlayerConfig;
    uint64 PlayerBindingRevision = 0;
    void BindWorldAudio(uint64 Run, uint64 Generation);
    void PublishWorldAudio();
    uint64 AudioFrameSerial{};
    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<UExperimentAudioConfig> AudioConfig;
    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<UExperimentCombatConfig> CombatConfig;
    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<UGoblinConfig> EncounterConfig;
    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<URevisitConfig> RevisitConfig;
    UPROPERTY(Transient) TObjectPtr<URevisitConfig> RevisitContent;
    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<USphericalWorldConfig> SphericalConfig;
    TWeakObjectPtr<ASphericalWorldRoot> SpatialRoot;
    UPROPERTY() TObjectPtr<USphericalNavigationComponent> WorldNavigation;
    UPROPERTY(Transient) TObjectPtr<USphericalNavigationConfig> NavigationConfig;
    bool PrepareWorldNavigation(uint64 Run, uint64 Generation);
    bool ExecuteBootstrapEffect(const experiment::ExperimentEffect& Effect);
    UPROPERTY()
    TObjectPtr<UTextRenderComponent> StatusText;
    UPROPERTY() TArray<TObjectPtr<ABootstrapMarker>> Markers;
    UPROPERTY() TObjectPtr<URevisitVoiceComponent> VoiceComponent;
    UPROPERTY() TObjectPtr<UExperimentCombatWorldComponent> CombatWorld;
    UPROPERTY() TObjectPtr<UEncounterBehaviorComponent> Encounter;
    UPROPERTY() TObjectPtr<URevisitLayoutComponent> RevisitLayout;
    UPROPERTY() TObjectPtr<URevisitPresentationComponent> Presentation;
    UPROPERTY() TObjectPtr<URevisitNarrativeComponent> Narrative;
    UPROPERTY() TObjectPtr<UExperimentAudioWorldComponent> WorldAudio;
    UPROPERTY() TObjectPtr<UExperimentWorldSnapshotComponent> Snapshot;
    UPROPERTY(Transient) TObjectPtr<UExperimentRecoveryWidget> RecoveryPanel;
    bool bChoosingRun = false, bRecoveryMenuFocused = false, bRecoveryHadCursor = false, bRecoveryBlocksControls = false;
    bool bRunOpenFailed = false;
    bool PrepareRunSelection();
    bool StartRun(uint64 SelectedRun, bool bPersistentChoice);
    uint64 PendingNextRun = 0;
    void BeginRequestedRun();
    void UpdateRecoveryPresentation();
    void ClearRecoveryPresentation();
    TWeakObjectPtr<APlayerController> RecoveryController;
    bool bGrayboxStopped = false;
    TWeakObjectPtr<UExperimentSubsystem> Adapter;
    experiment::RunId BindingRun = 0;
};
