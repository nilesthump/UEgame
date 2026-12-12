#include "ExperimentAdapter/BootstrapPlayerController.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "World/Spherical/SphericalMinimapComponent.h"
#include "Engine/GameInstance.h"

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
