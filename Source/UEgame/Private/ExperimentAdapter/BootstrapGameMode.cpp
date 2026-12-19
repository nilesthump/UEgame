#include "BootstrapGameMode.h"
#include "ExperimentWorldDirector.h"
#include "BootstrapPlayerController.h"
#include "World/Player/ExperimentCharacter.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerStart.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "Camera/CameraActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Engine/DirectionalLight.h"

ABootstrapGameMode::ABootstrapGameMode()
{
    DefaultPawnClass = AExperimentCharacter::StaticClass();
    PlayerControllerClass = ABootstrapPlayerController::StaticClass();
}

void ABootstrapGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    if (FParse::Param(FCommandLine::Get(), TEXT("B01RescueGraybox")) ||
        FParse::Param(FCommandLine::Get(), TEXT("B01AftermathGraybox")))
        DefaultPawnClass = ADefaultPawn::StaticClass();
    Super::InitGame(MapName, Options, ErrorMessage);
    UWorld* World = GetWorld();
    if (!World || TActorIterator<APlayerStart>(World)) return;
    const auto* Config = GetDefault<AExperimentWorldDirector>()->LoadSpatialConfig();
    const auto* Pawn = DefaultPawnClass ? DefaultPawnClass->GetDefaultObject<APawn>() : nullptr;
    const auto* Collision = Pawn ? Cast<UPrimitiveComponent>(Pawn->GetRootComponent()) : nullptr;
    if (!Config || !Collision || !Config->UpLocal.IsNormalized() || !(Config->RadiusMeters > 0)) return;
    const FVector Up = Config->UpLocal;
    const double Clearance = Collision->CalcBounds(FTransform::Identity).BoxExtent.Z + 2.0;
    const FVector Surface = (Config->CenterLocalMeters + Up * Config->RadiusMeters) * 100.0;
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    World->SpawnActor<APlayerStart>(Surface + Up * Clearance,
        FRotationMatrix::MakeFromXZ(Config->EastLocal, Up).Rotator(), Spawn);
}

void ABootstrapGameMode::StartPlay()
{
    Super::StartPlay();
    UWorld* World = GetWorld();
    World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(0, 180, 0));
    World->SpawnActor<AExperimentWorldDirector>(FVector(0, 0, 100), FRotator::ZeroRotator);
    if (DefaultPawnClass != ADefaultPawn::StaticClass()) return;
    ACameraActor* Camera = World->SpawnActor<ACameraActor>(FVector(600, 0, 100), FRotator(0, 180, 0));
    if (APlayerController* Controller = World->GetFirstPlayerController(); Controller && Camera)
    {
        Controller->SetViewTarget(Camera);
    }
}
