#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"

bool UExperimentCombatantComponent::ResetForRun(FSphericalMotionKey InKey,experiment::CombatRole Role,
    const UExperimentCombatConfig& Config)
{
    auto* Character=Cast<ACharacter>(GetOwner());
    if (!Character || !InKey.Run || !InKey.Entity || !InKey.BindingRevision || !InKey.SpatialRevision ||
        !Config.ValidateValues()) return false;
    if (Binding==InKey) return Runtime.State.role==Role;
    if (Binding.Run==InKey.Run && (Binding.RecoveryGeneration>InKey.RecoveryGeneration ||
        (Binding.RecoveryGeneration==InKey.RecoveryGeneration && Binding.BindingRevision>=InKey.BindingRevision))) return false;
    double Health;
    switch (Role)
    {
    case experiment::CombatRole::Player: Health=Config.PlayerHealth; break;
    case experiment::CombatRole::Child: Health=Config.ChildHealth; break;
    case experiment::CombatRole::Goblin: Health=Config.GoblinHealth; break;
    default: return false;
    }
    StopRun();
    Binding=InKey;
    Runtime.State={FCombatDataMapper::ToCore(InKey),Role,1,Health};
    if (Role==experiment::CombatRole::Goblin)
        Character->LandedDelegate.AddUniqueDynamic(this,&UExperimentCombatantComponent::RecordLanding);
    return true;
}

void UExperimentCombatantComponent::StopRun()
{
    if (auto* Character=Cast<ACharacter>(GetOwner()))
        Character->LandedDelegate.RemoveDynamic(this,&UExperimentCombatantComponent::RecordLanding);
    Binding={};
    Runtime={};
    UpdateBodyResponses(false);
    PendingLanding.reset();
}

void UExperimentCombatantComponent::UpdateBodyResponses(bool bFallen)
{
    auto* Character=Cast<ACharacter>(GetOwner());
    auto* Capsule=Character ? Character->GetCapsuleComponent() : nullptr;
    if (!IsValid(Capsule)) return;
    if (!bFallen)
    {
        if (!Standing) return;
        Capsule->SetCollisionResponseToChannel(ECC_Pawn,Standing->Pawn);
        Capsule->SetCollisionResponseToChannel(ECC_Camera,Standing->Camera);
        Capsule->SetCollisionResponseToChannel(ECC_Visibility,Standing->Visibility);
        Standing.reset();
        return;
    }
    if (Standing || Runtime.State.role==experiment::CombatRole::Player) return;
    // The fallen NPC remains a world actor, with floor support and identity.
    // Its standing capsule no longer blocks movement or the camera above it.
    Standing=FStandingResponses{Capsule->GetCollisionResponseToChannel(ECC_Pawn),
        Capsule->GetCollisionResponseToChannel(ECC_Camera),Capsule->GetCollisionResponseToChannel(ECC_Visibility)};
    Capsule->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
    Capsule->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    Capsule->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
}

void UExperimentCombatantComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    StopRun();
    Super::EndPlay(Reason);
}

bool UExperimentCombatantComponent::CanReceiveLaunch() const
{
    const auto* Character=Cast<ACharacter>(GetOwner());
    const auto* Motion=Character ? Character->GetCharacterMovement() : nullptr;
    // Match CharacterMovement::Launch eligibility before the group consumes
    // a club, a serial or the player's ability to act.
    return IsAlive() && !IsAirborneAfterParry() && Motion && Motion->IsActive() &&
        Motion->HasValidData() && Motion->MovementMode!=MOVE_None;
}

void UExperimentCombatantComponent::ApplyPlan(double Damage,double StaggerUntil,const FVector& LaunchVelocity)
{
    Runtime.State.health=FMath::Max(0.,Runtime.State.health-Damage);
    if (!IsAlive()) UpdateBodyResponses(true);
    Runtime.StaggerUntil=FMath::Max(StaggerUntil,Runtime.StaggerUntil);
    ++Runtime.State.revision;
    if (IsAlive() && !LaunchVelocity.IsNearlyZero())
    {
        ++Runtime.LaunchSerial;
        PendingLanding.reset();
        CastChecked<ACharacter>(GetOwner())->LaunchCharacter(LaunchVelocity,true,true);
    }
}

void UExperimentCombatantComponent::RecordLanding(const FHitResult& Hit)
{
    if (!IsAlive() || !IsAirborneAfterParry() || PendingLanding || !Hit.bBlockingHit) return;
    const auto* Motion=CastChecked<ACharacter>(GetOwner())->GetCharacterMovement();
    PendingLanding=experiment::LandingSnapshot{Runtime.LaunchSerial,Runtime.LaunchSerial,Runtime.ConsumedLaunch,
        FCombatDataMapper::Meters(Motion->Velocity),FCombatDataMapper::Direction(-Motion->GetGravityDirection()),0,0};
}

bool UExperimentCombatantComponent::SettleLanding(const UExperimentCombatConfig& Config)
{
    if (!PendingLanding) return true;
    auto Sample=*PendingLanding;
    Sample.activeSerial=Runtime.LaunchSerial;
    Sample.consumedSerial=Runtime.ConsumedLaunch;
    Sample.safeSpeed=Config.SafeLandingMetersPerSecond;
    Sample.damagePerExcessSpeed=Config.DamagePerExcessSpeed;
    const auto Damage=experiment::CombatRules::EvaluateLanding(Sample);
    if (!Damage) return false;
    PendingLanding.reset();
    Runtime.ConsumedLaunch=Runtime.LaunchSerial;
    ApplyPlan(*Damage,0,FVector::ZeroVector);
    return true;
}
