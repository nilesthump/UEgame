#include "ExperimentAdapter/BootstrapGameMode.h"
#include "ExperimentAdapter/BootstrapPlayerController.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "UI/Recovery/ExperimentRecoveryWidget.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentPlayerCameraManager.h"

namespace
{
bool ReadRunSelection(TArray<FCheckpointRunEntry>& Candidates)
{
    return UExperimentRecoveryCoordinator::DiscoverRunSelection(FPaths::ProjectSavedDir() / TEXT("Experiment/001/Runs"),Candidates);
}
}

bool AExperimentWorldDirector::PrepareRunSelection()
{
    if (!GetWorld()->GetAuthGameMode<ABootstrapGameMode>() || !Adapter->CanBindWorld(this)) return false;
    TArray<FCheckpointRunEntry> Candidates;
    bRunOpenFailed = !ReadRunSelection(Candidates);
    if (!bRunOpenFailed && Candidates.IsEmpty()) return false;
    Adapter->PendingRunSelection = this;
    bChoosingRun = true;
    SetActorTickEnabled(true);
    UpdateRecoveryPresentation();
    return true;
}

void AExperimentWorldDirector::BeginRequestedRun()
{
    const uint64 Previous = PendingNextRun;
    PendingNextRun = 0;
    const auto* Recovery = Adapter->GetRecoveryCoordinator();
    if (Previous != BindingRun || !Recovery || !Recovery->CanBeginNewRun() || !UsesPlayerPawn()) return;
    auto* PC = GetWorld()->GetFirstPlayerController();
    auto* Camera = PC ? Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager) : nullptr;
    const auto* Start = PC ? PC->StartSpot.Get() : nullptr;
    if (!Camera || !Start || !PC->IsLocalController()) return;

    // Reserve the replacement before releasing the terminal screen. Old scenery
    // and the outgoing pawn must not push the new pawn away from the start.
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Hero = GetWorld()->SpawnActor<AExperimentCharacter>(
        Start->GetActorLocation(), Start->GetActorRotation(), Spawn);
    if (!Hero) return;
    APawn* OldPawn = PC->GetPawn();
    Adapter->UnbindWorld(this);
    Narrative->ResetNarrative();
    Presentation->CancelPresentation();
    RevisitLayout->ResetLayout();
    RevisitContent = nullptr;
    BindingRun = 0;
    TransitionStep = ETransitionStep::Idle;
    SkipToken = SkipGeneration = PlacementFrame = 0;
    CoverOpacity = 0;
    bResumeEra = bSettlementStarted = bLayoutPublished = false;
    bEnvironmentReported = bTownReported = bGrayboxStopped = false;
    ConsumedRainEvents = 0;
    OldEraSeconds = 0;
    PC->UnPossess();
    if (IsValid(OldPawn)) OldPawn->Destroy();
    PC->Possess(Hero);
    PC->SetControlRotation(Start->GetActorRotation());
    Camera->ResetForNewRun(*Hero);
    StartRun(0, true);
}

bool AExperimentWorldDirector::CanAdvanceUnderCover(uint64 Generation) const
{
    // The standalone persistence harness owns no player, viewport or display.
    if (!UsesPlayerPawn() && GetWorld() && !GetWorld()->GetGameViewport()) return true;
    return Generation && Adapter.IsValid() && IsValid(RecoveryPanel) && RecoveryController.IsValid() &&
        RecoveryController.Get()==GetWorld()->GetFirstPlayerController() &&
        RecoveryPanel->GetOwningPlayer()==RecoveryController.Get() &&
        RecoveryPanel->HasCurrentCover(Adapter->GetRecoveryCoordinator(),Generation);
}

void AExperimentWorldDirector::UpdateRecoveryPresentation()
{
    auto* Coordinator = Adapter.IsValid() ? Adapter->GetRecoveryCoordinator() : nullptr;
    if (!bChoosingRun && !Coordinator) return;
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!IsValid(PC) || !PC->IsLocalController() || !PC->GetLocalPlayer() || !GetWorld()->GetGameViewport()) return;
    if (RecoveryController.Get() != PC)
    {
        ClearRecoveryPresentation();
        RecoveryController = PC;
    }
    if (RecoveryPanel && !RecoveryPanel->IsInViewport()) ClearRecoveryPresentation();
    if (!RecoveryPanel)
    {
        RecoveryController = PC;
        RecoveryPanel = CreateWidget<UExperimentRecoveryWidget>(PC);
        if (!RecoveryPanel || !RecoveryPanel->AddToPlayerScreen(60)) { RecoveryPanel = nullptr; return; }
        if (bChoosingRun)
        {
            TArray<FCheckpointRunEntry> Candidates;
            const bool bReadOk = ReadRunSelection(Candidates);
            bRunOpenFailed = bRunOpenFailed || !bReadOk;
            RecoveryPanel->ShowRunSelection(MoveTemp(Candidates), [this](uint64 Selected)
            {
                if (!bChoosingRun || !StartRun(Selected, true)) return false;
                auto* Active = Adapter->GetRecoveryCoordinator();
                RecoveryPanel->Bind(Active);
                if (Selected && Active->GetState() == EExperimentRecoveryState::AwaitingContinue)
                    Active->RequestRecovery();
                return true;
            },ReadRunSelection);
            if (bRunOpenFailed) RecoveryPanel->ReportRunOpenFailure();
        }
        else RecoveryPanel->Bind(Coordinator);
    }
    const bool Block = bChoosingRun || !Coordinator->AllowsGameplay();
    if (Block != bRecoveryBlocksControls)
    {
        if (auto* Local = Cast<ABootstrapPlayerController>(PC)) Local->SetRecoveryControlsBlocked(Block);
        PC->SetIgnoreMoveInput(Block);
        PC->SetIgnoreLookInput(Block);
        bRecoveryBlocksControls = Block;
    }
    using State = EExperimentRecoveryState;
    const State Phase = Coordinator ? Coordinator->GetState() : State::Detached;
    const bool Menu = bChoosingRun || Phase == State::AwaitingContinue || Phase == State::RecoveryPaused ||
        Phase == State::ExportPaused || Phase == State::Terminal;
    if (Menu == bRecoveryMenuFocused) return;
    bRecoveryMenuFocused = Menu;
    if (auto* LocalController = Cast<ABootstrapPlayerController>(PC))
        LocalController->SetRecoveryMenuActive(Menu);
    if (Menu)
    {
        bRecoveryHadCursor = PC->bShowMouseCursor;
        PC->bShowMouseCursor = true;
        FInputModeGameAndUI Mode;
        Mode.SetWidgetToFocus(RecoveryPanel->TakeWidget());
        PC->SetInputMode(Mode);
        RecoveryPanel->SetUserFocus(PC);
    }
    else
    {
        PC->bShowMouseCursor = bRecoveryHadCursor;
        PC->SetInputMode(FInputModeGameOnly{});
    }
}

void AExperimentWorldDirector::ClearRecoveryPresentation()
{
    if (auto* PC = RecoveryController.Get())
    {
        if (bRecoveryBlocksControls)
        {
            if (auto* Local = Cast<ABootstrapPlayerController>(PC)) Local->SetRecoveryControlsBlocked(false);
            PC->SetIgnoreMoveInput(false);
            PC->SetIgnoreLookInput(false);
        }
        if (bRecoveryMenuFocused)
        {
            if (auto* LocalController = Cast<ABootstrapPlayerController>(PC))
                LocalController->SetRecoveryMenuActive(false);
            PC->bShowMouseCursor = bRecoveryHadCursor;
            PC->SetInputMode(FInputModeGameOnly{});
        }
    }
    if (RecoveryPanel) RecoveryPanel->RemoveFromParent();
    RecoveryPanel = nullptr;
    RecoveryController.Reset();
    bRecoveryMenuFocused = bRecoveryBlocksControls = false;
}
