#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/PlayerDataMapper.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void AExperimentPlayerCameraManager::ResetForNewRun(AExperimentCharacter& Character)
{
    bFirstPerson=false;
    Revision=1;
    Serial=0;
    Aim.Reset();
    TangentHeading=FPlayerDataMapper::Tangent(Character.GetActorForwardVector(),
        Character.GetActorUpVector(),Character.GetActorRightVector());
    ApplyView(Character,false);
}

void AExperimentPlayerCameraManager::ApplyView(AExperimentCharacter& Character,bool bToggle)
{
    if (bToggle) { bFirstPerson = !bFirstPerson; ++Revision; Aim.Reset(); }
    Character.ApplyPlayerView(bFirstPerson);
}

void AExperimentPlayerCameraManager::ProcessViewRotation(float DeltaTime,FRotator& Rotation,FRotator& Delta)
{
    const auto* Character = PCOwner ? Cast<AExperimentCharacter>(PCOwner->GetPawn()) : nullptr;
    const auto* Config = Character ? Character->GetPlayerConfig() : nullptr;
    if (!Config || !Character->PlayerMovement()->GetMotionKey().Run)
    {
        Super::ProcessViewRotation(DeltaTime,Rotation,Delta);
        return;
    }
    const FVector Up = -Character->PlayerMovement()->GetGravityDirection();
    const FVector OldView = Rotation.Vector();
    TangentHeading = FPlayerDataMapper::Tangent(OldView,Up,TangentHeading).RotateAngleAxis(Delta.Yaw,Up);
    const double LocalPitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(OldView,Up),-1.,1.)));
    const double Pitch = FMath::DegreesToRadians(FMath::Clamp(LocalPitch+Delta.Pitch,-double(Config->MaxPitchDegrees),double(Config->MaxPitchDegrees)));
    const FVector Direction = TangentHeading*FMath::Cos(Pitch) + Up*FMath::Sin(Pitch);
    Rotation = FRotationMatrix::MakeFromXY(Direction,FVector::CrossProduct(Up,TangentHeading)).Rotator();
    Delta = FRotator::ZeroRotator;
}

void AExperimentPlayerCameraManager::DoUpdateCamera(float DeltaTime)
{
    Super::DoUpdateCamera(DeltaTime);
    ++Serial;
    Aim.Reset();
    const auto* Character = PCOwner ? Cast<AExperimentCharacter>(PCOwner->GetPawn()) : nullptr;
    if (!Character || PCOwner->GetViewTarget() != Character) return;
    const auto Key = Character->PlayerMovement()->GetMotionKey();
    const auto& View = GetCameraCacheView();
    const auto Time = Character->SamplePlayerWorldSeconds();
    if (!Key.Run || !Time || View.Location.ContainsNaN() || View.Rotation.ContainsNaN()) return;
    Aim.Emplace(FPlayerAimFrame{Key,Revision,Serial,GFrameCounter,*Time,
        View.Location,View.Rotation.Vector(),bFirstPerson});
}
