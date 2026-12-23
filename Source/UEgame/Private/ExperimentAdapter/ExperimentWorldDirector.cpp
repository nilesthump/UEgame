#include "ExperimentWorldDirector.h"
#include "ExperimentSubsystem.h"
#include "Audio/RevisitVoiceComponent.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatConfig.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentPresentationComponent.h"
#include "Environment/EnvironmentTransitionComponent.h"
#include "Revisit/RevisitConfig.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "BootstrapMarker.h"
#include "BootstrapGameMode.h"
#include "BootstrapPlayerController.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "BootstrapTextPreview.h"
#include "Engine/GameViewportClient.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

AExperimentWorldDirector::AExperimentWorldDirector()
{
    PrimaryActorTick.bCanEverTick = true;
    TreeConfig = TSoftObjectPtr<UTreeGeometryConfig>(FSoftObjectPath(
        TEXT("/Game/UEgame/World/Trees/DA_TreeGeometry.DA_TreeGeometry")));
    EnvironmentConfig = TSoftObjectPtr<UEnvironmentConfig>(FSoftObjectPath(
        TEXT("/Game/UEgame/Environment/DA_Environment.DA_Environment")));
    Forest = CreateDefaultSubobject<UTreeWorldComponent>(TEXT("Forest"));
    Environment = CreateDefaultSubobject<UEnvironmentWorldComponent>(TEXT("Environment"));
    Weather = CreateDefaultSubobject<UEnvironmentPresentationComponent>(TEXT("Weather"));
    Era = CreateDefaultSubobject<UEnvironmentTransitionComponent>(TEXT("Era"));
    EncounterConfig = TSoftObjectPtr<UGoblinConfig>(FSoftObjectPath(
        TEXT("/Game/UEgame/World/Goblin/DA_Goblin.DA_Goblin")));
    CombatConfig = TSoftObjectPtr<UExperimentCombatConfig>(FSoftObjectPath(
        TEXT("/Game/UEgame/Combat/DA_Combat.DA_Combat")));
    RevisitConfig = TSoftObjectPtr<URevisitConfig>(FSoftObjectPath(
        TEXT("/Game/UEgame/Revisit/DA_Revisit.DA_Revisit")));
    AudioConfig = TSoftObjectPtr<UExperimentAudioConfig>(FSoftObjectPath(
        TEXT("/Game/UEgame/Audio/Runtime/DA_ExperimentAudio.DA_ExperimentAudio")));
    SphericalConfig = TSoftObjectPtr<USphericalWorldConfig>(FSoftObjectPath(
        TEXT("/Game/UEgame/World/Spherical/DA_SphericalWorld.DA_SphericalWorld")));
    PrimaryActorTick.bStartWithTickEnabled = false;
    StatusText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("BootstrapStatus"));
    VoiceComponent = CreateDefaultSubobject<URevisitVoiceComponent>(TEXT("RevisitVoice"));
    CombatWorld = CreateDefaultSubobject<UExperimentCombatWorldComponent>(TEXT("CombatWorld"));
    Encounter = CreateDefaultSubobject<UEncounterBehaviorComponent>(TEXT("Encounter"));
    RevisitLayout = CreateDefaultSubobject<URevisitLayoutComponent>(TEXT("RevisitLayout"));
    Presentation = CreateDefaultSubobject<URevisitPresentationComponent>(TEXT("RevisitPresentation"));
    Narrative = CreateDefaultSubobject<URevisitNarrativeComponent>(TEXT("RevisitNarrative"));
    WorldAudio = CreateDefaultSubobject<UExperimentAudioWorldComponent>(TEXT("WorldAudio"));
    Snapshot = CreateDefaultSubobject<UExperimentWorldSnapshotComponent>(TEXT("WorldSnapshot"));
    WorldNavigation = CreateDefaultSubobject<USphericalNavigationComponent>(TEXT("SphericalNavigation"));
    SetRootComponent(StatusText);
    StatusText->SetText(FText::FromString(TEXT("B01: preparing bootstrap")));
    StatusText->SetWorldSize(40.f);
    StatusText->SetHorizontalAlignment(EHTA_Center);
}
void AExperimentWorldDirector::BindWorldAudio(uint64 Run, uint64 Generation)
{
    auto* Instance = GetGameInstance();
    auto* Host = Instance ? Instance->GetSubsystem<UExperimentSubsystem>() : nullptr;
    if (Host && Host->IsCurrentBinding(this, Run))
        WorldAudio->Bind({Run, 1, Generation}, AudioConfig.LoadSynchronous(), Host->GetAudioSettings());
}
bool AExperimentWorldDirector::IsBootstrapAssembled() const
{
    if (IsActorBeingDestroyed() || !IsValid(StatusText) || !StatusText->IsRegistered() ||
        StatusText->GetWorld() != GetWorld() || !SpatialRoot.IsValid() || !SpatialRoot->GetResolvedFrame()) return false;
    if (UsesPlayerPawn())
    {
        const auto* Local = Cast<ABootstrapPlayerController>(GetWorld()->GetFirstPlayerController());
        return WorldNavigation->GetBuildStatus() == ESphericalNavResult::Ready && Local && Local->IsPlayerControlReady() &&
            (!UsesEncounter() || (Encounter->IsReady() && Environment->IsEnvironmentReady()));
    }
    if (!bEncounterFixture) return true;
    const auto* Controller = GetWorld()->GetFirstPlayerController();
    return HasReadyEncounterMarkers() && Controller && Controller->IsLocalController() &&
        Controller->PlayerInput && InputComponent && BootstrapInput.Get() == InputComponent.Get() && InputComponent->IsRegistered() &&
        Controller->IsInputComponentInStack(InputComponent);
}
bool AExperimentWorldDirector::HasReadyEncounterMarkers() const
{
    if (Markers.Num() != 7) return false;
    for (const auto& Marker : Markers)
        if (!IsValid(Marker) || !Marker->IsReady() || Marker->GetWorld() != GetWorld()) return false;
    return true;
}
void AExperimentWorldDirector::BeginPlay()
{
    Super::BeginPlay();
    if (UGameInstance* Instance = GetGameInstance())
        Adapter = Instance->GetSubsystem<UExperimentSubsystem>();
    bRescueFixture = FParse::Param(FCommandLine::Get(), TEXT("B01RescueGraybox"));
    bEncounterFixture = bRescueFixture || FParse::Param(FCommandLine::Get(), TEXT("B01AftermathGraybox"));
#if WITH_DEV_AUTOMATION_TESTS
    FString Run;
    FGuid Id;
    bIsolatedPlayer = FParse::Param(FCommandLine::Get(),TEXT("ExperimentIsolatedPlayer")) &&
        FParse::Value(FCommandLine::Get(),TEXT("ExperimentTestRun="),Run) &&
        FGuid::ParseExact(Run,EGuidFormats::Digits,Id) && Id.IsValid();
#endif
    if (Adapter.IsValid() && !bEncounterFixture && PrepareRunSelection()) return;
    StartRun(0, false);
}
bool AExperimentWorldDirector::StartRun(uint64 SelectedRun, bool bPersistentChoice)
{
    if (!Adapter.IsValid()) return false;
    const bool bMaySelect = !bEncounterFixture && Adapter->CanBindWorld(this) &&
        GetWorld()->GetAuthGameMode<ABootstrapGameMode>();
    BindingRun = bPersistentChoice ? Adapter->BindPersistentWorld(this, FPaths::ProjectSavedDir() / TEXT("Experiment/001"), SelectedRun)
                                  : Adapter->BindWorld(this);
    if (BindingRun == 0)
    {
        if (bMaySelect)
        {
            bRunOpenFailed = true;
            bChoosingRun = true;
            Adapter->PendingRunSelection = this;
            SetActorTickEnabled(true);
            UpdateRecoveryPresentation();
            return false;
        }
        // A rejected director must leave the active world's presentation and input alone.
        Adapter.Reset();
        SetActorHiddenInGame(true);
        return false;
    }
    bChoosingRun = false;
    bRunOpenFailed = false;
    UpdateRecoveryPresentation();
    if (bEncounterFixture) Markers.SetNum(7);
    SetActorTickEnabled(true);
    TryStartBootstrap();
    return true;
}
void AExperimentWorldDirector::TryStartBootstrap()
{
    RefreshPlayerAssembly();
    RefreshEncounter();
    if (bEncounterFixture)
    {
        for (int32 Index = 0; Index < Markers.Num(); ++Index)
        {
            if (IsValid(Markers[Index])) continue;
            auto* Marker = GetWorld()->SpawnActor<ABootstrapMarker>(
                GetActorLocation() + FVector(0, 0, -60.f - Index * 28.f), FRotator::ZeroRotator);
            Markers[Index] = Marker;
            if (Marker) Marker->InitializeMarker(Index == 0 ? TEXT("Player") :
                Index == 1 ? TEXT("Child") : FString::Printf(TEXT("Threat %d"), Index - 1), bRescueFixture || Index != 1);
        }
        if (!HasReadyEncounterMarkers()) return;
        auto* Controller = GetWorld()->GetFirstPlayerController();
        if (!Controller || !Controller->IsLocalController() || !Controller->PlayerInput ||
            (InputComponent && !InputComponent->IsRegistered())) return;
        if (!Controller->IsInputComponentInStack(InputComponent)) EnableInput(Controller);
        if (BootstrapInput.Get() != InputComponent.Get())
        {
            InputComponent->BindKey(EKeys::E, IE_Pressed, this, bRescueFixture
                ? &AExperimentWorldDirector::SpotOrStrike : &AExperimentWorldDirector::ObserveBootstrapAftermath);
            if (bRescueFixture)
                InputComponent->BindKey(EKeys::F, IE_Pressed, this, &AExperimentWorldDirector::CastAtThreat);
            BootstrapInput = InputComponent;
        }
    }
    const auto BeforeReady = Adapter->View();
    if (BeforeReady && Adapter->NotifyReadyForGeneration(this, BindingRun, BeforeReady->recoveryGeneration))
    {
        SetActorTickEnabled(bRescueFixture || Adapter->GetRecoveryCoordinator());
        // Only the accepted Session projection drives this bootstrap feedback.
        const auto View = Adapter->View();
        if (View.IsSet() && View->phase == experiment::ExperimentPhase::Rescue)
        {
            const TCHAR* Prompt = TEXT("B01: bootstrap ready");
            if (bRescueFixture) Prompt = TEXT("GRAYBOX: E = spot threats");
            else if (!Markers.IsEmpty()) Prompt = TEXT("B01 GRAYBOX: E = observe aftermath");
            StatusText->SetText(FText::FromString(Prompt));
            UE_LOG(LogTemp, Display, TEXT("B01 bootstrap world ready: Run=%llu"),
                static_cast<unsigned long long>(BindingRun));
        }
    }
}
void AExperimentWorldDirector::EndPlay(const EEndPlayReason::Type Reason)
{
    Narrative->ResetNarrative();
    Presentation->CancelPresentation();
    RevisitLayout->ResetLayout();
    ClearRecoveryPresentation();
    ReleaseSpatialWorld();
    VoiceComponent->ResetForBinding();
    WorldAudio->ResetForBinding();
    if (TextPreview.IsValid() && GetWorld()->GetGameViewport())
        GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(TextPreview.ToSharedRef());
    TextPreview.Reset();
    RemoveTownDialogue();
    RemoveTransitionCover();
    if (Adapter.IsValid()) Adapter->UnbindWorld(this);
    for (const auto& Marker : Markers) if (IsValid(Marker)) Marker->Destroy();
    Markers.Reset();
    for (const auto& Marker : TownMarkers) if (IsValid(Marker)) Marker->Destroy();
    TownMarkers.Reset();
    BindingRun = 0;
    Adapter.Reset();
    Super::EndPlay(Reason);
}

bool AExperimentWorldDirector::HasObservableAftermath() const
{
    return !bRescueFixture && !bGrayboxStopped && HasReadyEncounterMarkers() && !Markers[1]->IsAlive();
}
experiment::EncounterSnapshot AExperimentWorldDirector::SampleBootstrapEncounter(
    experiment::RunId Run, experiment::BatchId Batch) const
{
    experiment::EncounterSnapshot Sample{Run, Batch};
    if (Adapter.IsValid() && Adapter->IsCurrentBinding(this, Run))
        Sample.recoveryGeneration = Adapter->View()->recoveryGeneration;
    if (!HasReadyEncounterMarkers()) return Sample;
    Sample.valid = true;
    Sample.playerAlive = Markers[0]->IsAlive();
    Sample.childAlive = Markers[1]->IsAlive();
    Sample.allFiveThreatsDead = true;
    for (int32 Index = 2; Index < 7; ++Index) Sample.allFiveThreatsDead &= !Markers[Index]->IsAlive();
    return Sample;
}
ABootstrapMarker* AExperimentWorldDirector::NextRescueThreat() const
{
    if (!bRescueFixture || bGrayboxStopped || Markers.Num() != 7) return nullptr;
    ABootstrapMarker* Next = nullptr;
    for (int32 Index = 0; Index < Markers.Num(); ++Index)
    {
        auto* Marker = Markers[Index].Get();
        if (!IsValid(Marker) || !Marker->IsReady() || Marker->GetWorld() != GetWorld()) return nullptr;
        if (Index >= 2 && !Next && Marker->IsAlive()) Next = Marker;
    }
    return Next;
}
void AExperimentWorldDirector::SpotOrStrike()
{
    AdvanceBootstrapRescue(experiment::ActionKind::Sword);
}
void AExperimentWorldDirector::CastAtThreat()
{
    AdvanceBootstrapRescue(experiment::ActionKind::Magic);
}
void AExperimentWorldDirector::AdvanceBootstrapRescue(experiment::ActionKind Kind)
{
    if (Adapter.IsValid() && Adapter->AdvanceBootstrapRescue(this, BindingRun, Kind) && !bGrayboxStopped)
        StatusText->SetText(FText::FromString(TEXT("GRAYBOX: E = sword, F = magic")));
}
void AExperimentWorldDirector::ObserveBootstrapAftermath()
{
    if (Adapter.IsValid() && HasObservableAftermath()) Adapter->ObserveBootstrapAftermath(this, BindingRun);
}
bool AExperimentWorldDirector::ExecuteBootstrapEffect(const experiment::ExperimentEffect& Effect)
{
    if (!Adapter.IsValid() || !Adapter->IsCurrentBinding(this, Effect.runId)) return false;
    if (Effect.kind == experiment::EffectKind::StopRescue)
    {
        if (auto* Player = PlayerCharacter.Get()) Player->StopPlayerActions(EPlayerInterruption::Phase);
        bGrayboxStopped = true;
        DisableInput(GetWorld()->GetFirstPlayerController());
        return true;
    }
    if (UsesEncounter() && (Effect.kind==experiment::EffectKind::BeginTimeSkip ||
        Effect.kind==experiment::EffectKind::ResumeTimeSkip)) return BeginEraChange(Effect);
    if (Effect.kind == experiment::EffectKind::StopRun && (bGrayboxStopped || UsesEncounter()))
    {
        const auto View = Adapter->View();
        if (!View.IsSet() || View->phase != experiment::ExperimentPhase::Ended) return false;
        if (auto* Player = PlayerCharacter.Get()) Player->StopPlayerActions(EPlayerInterruption::Phase);
        VoiceComponent->ResetForBinding();
        if (Adapter->GetRecoveryCoordinator())
            WorldAudio->FreezeMedia(WorldAudio->GetCheckpointBinding());
        else
            WorldAudio->ResetForBinding();
        if (UsesEncounter())
        {
            StatusText->SetVisibility(false);
            return true;
        }
        if (View->crowdContentDelivered && View->teacherRecallDelivered)
        {
            DisableInput(GetWorld()->GetFirstPlayerController());
            SetActorTickEnabled(Adapter->GetRecoveryCoordinator() != nullptr);
            StatusText->SetText(FText::FromString(TEXT("B01 GRAYBOX: revisit complete")));
            return true;
        }
        StatusText->SetText(FText::FromString(TEXT("B01 GRAYBOX: ended - child dead")));
        ShowBootstrapTextPreview();
        return true;
    }
    if (Effect.kind == experiment::EffectKind::BeginTimeSkip && bGrayboxStopped)
    {
        return BeginBootstrapSkip(Effect.requestId);
    }
    if (Effect.kind == experiment::EffectKind::RestoreControl && TransitionStep == ETransitionStep::FadeIn)
    {
        TransitionStep = ETransitionStep::Restoring;
        return true;
    }
    return false;
}

void AExperimentWorldDirector::ShowBootstrapTextPreview()
{
    // Separate opt-in: draft content is a display probe, not production narration.
    if (!FParse::Param(FCommandLine::Get(), TEXT("B01DraftTextPreview")) ||
        TextPreview.IsValid() || !GetWorld()->GetGameViewport()) return;
    FString Csv;
    FBootstrapTextEntry Entry;
    if (!FFileHelper::LoadFileToString(Csv, *(FPaths::ProjectDir() / TEXT("spec/contracts/narrative/TEXT.csv"))) ||
        !LoadBootstrapTextPreview(Csv, Entry))
    {
        UE_LOG(LogTemp, Error, TEXT("B01 draft preview: missing or invalid NAR-0004 source"));
        return;
    }
    const FString Display = FString::Printf(TEXT("B01 DRAFT PREVIEW | %s | %s\n%s: %s"),
        *Entry.Id, *Entry.Status, *Entry.Speaker, *Entry.Text);
    TextPreview = SNew(SBox).VAlign(VAlign_Bottom).HAlign(HAlign_Center).Padding(FMargin(24.f, 24.f, 24.f, 48.f))
        [SNew(SBorder).Padding(16.f).BorderBackgroundColor(FLinearColor::Black)
            [SNew(STextBlock).Text(FText::FromString(Display))
                .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 24))
                .ColorAndOpacity(FLinearColor::White).WrapTextAt(1050.f)]];
    TextPreview->SetVisibility(EVisibility::HitTestInvisible);
    GetWorld()->GetGameViewport()->AddViewportWidgetContent(TextPreview.ToSharedRef(), 10);
    UE_LOG(LogTemp, Display, TEXT("B01 draft preview attached: %s (%s)"), *Entry.Id, *Entry.Status);
}
