#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "Revisit/RevisitLayoutComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Widgets/SWindow.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace RevisitTest
{
inline void RestoreLocalWindow(UWorld& World)
{
#if PLATFORM_WINDOWS
    auto* Client = World.GetGameViewport();
    const auto Window = Client ? Client->GetWindow() : nullptr;
    const auto Native = Window ? Window->GetNativeWindow() : nullptr;
    HWND Handle = Native ? static_cast<HWND>(Native->GetOSWindowHandle()) : nullptr;
    unsigned long OwnerId = 0;
    if (Handle && ::GetWindowThreadProcessId(Handle,&OwnerId) && OwnerId == ::GetCurrentProcessId() &&
        !::IsWindowVisible(Handle) && !::IsIconic(Handle)) Window->Restore();
#endif
}

// Keep the normal possessed pawn, radial movement and camera so periodic captures
// validate the same real player binding throughout a long display test.
inline bool Face(AExperimentPlayerController& PC, ASphericalWorldRoot& Root,
    const FPreparedRevisitLayout& Scene, experiment::RevisitSlot Role, double Meters, bool bAwayFromCrowd = false)
{
    auto* Pawn = Cast<AExperimentCharacter>(PC.GetPawn());
    auto* Speaker = Role == experiment::RevisitSlot::Crowd ? Scene.CrowdActor.Get() : Scene.TeacherActor.Get();
    const auto* Frame = Root.GetResolvedFrame();
    if (!Pawn || PC.GetViewTarget() != Pawn || !Speaker || !Frame || !Scene.CrowdActor.IsValid()) return false;
    const FVector Center = FSphericalDataMapper::Centimeters(Frame->centerMeters);
    const FVector Actor = Speaker->GetActorLocation();
    const FVector Towards = bAwayFromCrowd ?
        (Actor-Scene.CrowdActor->GetActorLocation()).GetSafeNormal() : Speaker->GetActorForwardVector();
    const FVector Up = (Actor + Towards*(Meters*100.)-Center).GetSafeNormal();
    const FVector Ground = Center+Up*(Frame->radiusMeters*100.);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RevisitPlayerPlacement),true,Pawn);
    FHitResult Hit;
    if (!PC.GetWorld()->LineTraceSingleByChannel(Hit,Ground+Up*45.,Ground-Up*80.,ECC_Visibility,Query) ||
        Hit.GetComponent() != Root.GetSurface()) return false;
    const FVector Position = Hit.ImpactPoint+Up*(Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.);
    const auto Heading = FRotationMatrix::MakeFromZX(Up,Actor-Position);
    Pawn->PlayerMovement()->StopMovementImmediately();
    if (!Pawn->SetActorLocationAndRotation(Position,Heading.ToQuat(),false,nullptr,ETeleportType::TeleportPhysics))
        return false;
    PC.SetControlRotation(Heading.Rotator());
    return true;
}
}
#endif
