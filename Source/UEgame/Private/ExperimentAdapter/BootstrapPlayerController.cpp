#include "ExperimentAdapter/BootstrapPlayerController.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "World/Spherical/SphericalMinimapComponent.h"
#include "Engine/GameInstance.h"
#include "Components/InputComponent.h"
#include "UI/Audio/ExperimentAudioSettingsWidget.h"
#include "InputCoreTypes.h"

ABootstrapPlayerController::ABootstrapPlayerController()
{
    Minimap = CreateDefaultSubobject<USphericalMinimapComponent>(TEXT("SphericalMinimap"));
}

void ABootstrapPlayerController::BeginPlay()
{
    Super::BeginPlay();
    if (IsLocalController() && GetGameInstance())
        GetGameInstance()->GetSubsystem<UExperimentSubsystem>()->BindPlayerPresentation(this);
}

void ABootstrapPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::F10, IE_Pressed, this, &ABootstrapPlayerController::ToggleAudioSettings);
    InputComponent->BindKey(EKeys::Gamepad_Special_Right, IE_Pressed, this, &ABootstrapPlayerController::ToggleAudioSettings);
}

void ABootstrapPlayerController::ToggleAudioSettings()
{
    if (bRecoveryMenuActive) return;
    if (AudioPanel) { CloseAudioSettings(); return; }
    if (!IsLocalController() || !GetLocalPlayer()) return;
    AudioPanel = CreateWidget<UExperimentAudioSettingsWidget>(this);
    if (!AudioPanel || !AudioPanel->AddToPlayerScreen(40)) { AudioPanel = nullptr; return; }
    SetPlayerInputBlocked(true);
    AudioPanel->OnCloseRequested.AddUObject(this, &ABootstrapPlayerController::CloseAudioSettings);
    bCursorBeforeAudio = bShowMouseCursor;
    bShowMouseCursor = true;
    FInputModeUIOnly Mode;
    Mode.SetWidgetToFocus(AudioPanel->TakeWidget());
    SetInputMode(Mode);
    AudioPanel->SetUserFocus(this);
}

void ABootstrapPlayerController::SetRecoveryMenuActive(bool bActive)
{
    bRecoveryMenuActive = bActive;
    if (bActive) CloseAudioSettings();
}

void ABootstrapPlayerController::SetRecoveryControlsBlocked(bool bBlocked)
{
    bRecoveryControlsBlocked = bBlocked;
    SetPlayerInputBlocked(bRecoveryControlsBlocked || AudioPanel != nullptr);
}

void ABootstrapPlayerController::CloseAudioSettings()
{
    if (!AudioPanel) return;
    AudioPanel->OnCloseRequested.RemoveAll(this);
    AudioPanel->RemoveFromParent();
    AudioPanel = nullptr;
    SetPlayerInputBlocked(bRecoveryControlsBlocked);
    bShowMouseCursor = bCursorBeforeAudio;
    SetInputMode(FInputModeGameOnly{});
}

void ABootstrapPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
    CloseAudioSettings();
    Super::EndPlay(Reason);
}
