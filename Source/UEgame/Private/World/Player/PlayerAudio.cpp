#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

void AExperimentCharacter::OnJumped_Implementation()
{
    Super::OnJumped_Implementation();
    QueueMovementCue(EWorldAudioCue::Jump,GetActorLocation());
}

void AExperimentCharacter::DiscardPendingAudio()
{
    PendingMovement.Reset();
    LastSupport.Reset();
    StrideCm=0.;
}

void AExperimentCharacter::QueueMovementCue(EWorldAudioCue Cue,FVector At)
{
    if (Cue!=EWorldAudioCue::FootstepForest)
    {
        LastSupport.Reset();
        StrideCm=0.;
    }
    if (!CanPlay() || PendingMovement.Num()>=8 || MovementSerial==MAX_uint64) return;
    const auto Key=PlayerMovement()->GetMotionKey();
    PendingMovement.Add({{Key.Entity,Key.BindingRevision,GetRootComponent(),EWorldAudioDomain::Movement},
        ++MovementSerial,WorldAudioCueId(Cue),At});
}

void AExperimentCharacter::AppendAudioFrame(FWorldAudioFrame& Out)
{
    const auto* Movement=PlayerMovement();
    const auto Key=Movement->GetMotionKey();
    if (!CanPlay() || Out.World.Run!=Key.Run || Out.World.RecoveryGeneration!=Key.RecoveryGeneration) return;
    Out.Sources.Add({Key.Entity,Key.BindingRevision,GetRootComponent(),EWorldAudioDomain::Movement});
    // Sample completed movement, never the input key. A jump, dodge, teleport
    // or change of support must not pay out a stride on the next grounded frame.
    auto* Support=GetMovementBase();
    if (IsValid(Support) && Movement->IsMovingOnGround() && Movement->IsMotionGrounded())
    {
        const FVector Here=GetActorLocation();
        const auto& Transform=Support->GetComponentTransform();
        if (LastSupport.Get()==Support)
        {
            const FVector Up=GetActorUpVector();
            const auto Travel=Here-Transform.TransformPosition(LastSupportPosition);
            const double Distance=FVector::VectorPlaneProject(Travel,Up).Size();
            const double Speed=FVector::VectorPlaneProject(GetVelocity(),Up).Size();
            const double Limit=FMath::Max<double>(Speed,Movement->MaxWalkSpeed)*GetWorld()->GetDeltaSeconds()*1.5+2.;
            if (Speed<1. || Distance>Limit) StrideCm=0.;
            else
            {
                StrideCm+=Distance;
                const double Step=FMath::Clamp(65.+Speed*.13,75.,145.);
                if (StrideCm>=Step)
                {
                    QueueMovementCue(EWorldAudioCue::FootstepForest,Here-Up*GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
                    StrideCm=FMath::Fmod(StrideCm,Step);
                }
            }
        }
        else StrideCm=0.;
        LastSupport=Support;
        LastSupportPosition=Transform.InverseTransformPosition(Here);
    }
    else
    {
        LastSupport.Reset();
        StrideCm=0.;
    }
    Out.Events.Append(PendingMovement);
    PendingMovement.Reset();
}
