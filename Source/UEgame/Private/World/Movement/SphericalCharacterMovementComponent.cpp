#include "World/Movement/SphericalCharacterMovementComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"

USphericalCharacterMovementComponent::USphericalCharacterMovementComponent()
{
    bOrientRotationToMovement = true;
    bUseControllerDesiredRotation = false;
    bUseRVOAvoidance = false;
    SetGroundMovementMode(MOVE_Walking);
}

const experiment::SphericalFrame* USphericalCharacterMovementComponent::ResolveFrame() const
{
    const auto* Root = SpatialRoot.Get();
    if (!Root || !HasValidData() || Root->GetWorld() != GetWorld() ||
        CharacterOwner->GetCharacterMovement() != this || UpdatedComponent != CharacterOwner->GetCapsuleComponent()) return nullptr;
    return Root->GetResolvedFrameForRun(MotionKey.Run, MotionKey.RecoveryGeneration, MotionKey.SpatialRevision);
}

bool USphericalCharacterMovementComponent::AlignToRadius(const experiment::SphericalFrame& Frame)
{
    const FVector Center = FSphericalDataMapper::Centimeters(Frame.centerMeters);
    const FVector Up = (UpdatedComponent->GetComponentLocation() - Center).GetSafeNormal();
    if (Up.ContainsNaN() || Up.IsNearlyZero()) return false;
    SetGravityDirection(-Up);
    const FQuat Current = UpdatedComponent->GetComponentQuat();
    if (!Current.GetUpVector().Equals(Up, 1.e-6))
    {
        const FQuat Aligned = FQuat::FindBetweenNormals(Current.GetUpVector(), Up) * Current;
        MoveUpdatedComponent(FVector::ZeroVector, Aligned.GetNormalized(), true);
        bForceNextFloorCheck = true;
    }
    return true;
}

bool USphericalCharacterMovementComponent::BindMotionContext(FSphericalMotionKey Key, ASphericalWorldRoot& Root,
    const FSphericalLocomotionProfile& Profile)
{
    if (!Key.Run || !Key.Entity || !Key.BindingRevision || !Key.SpatialRevision ||
        !Root.GetResolvedFrameForRun(Key.Run, Key.RecoveryGeneration, Key.SpatialRevision) || Root.GetWorld() != GetWorld() ||
        !FMath::IsFinite(Profile.WalkSpeed) || !FMath::IsFinite(Profile.JogSpeed) || !FMath::IsFinite(Profile.RunSpeed) ||
        Profile.WalkSpeed <= 0.f || Profile.JogSpeed <= Profile.WalkSpeed || Profile.RunSpeed <= Profile.JogSpeed)
        return false;
    if (MotionKey.Run && !ResolveFrame()) ResetMotionContext();
    if (MotionKey.Run)
        return MotionKey == Key && SpatialRoot.Get() == &Root && ResolveFrame() &&
            Speeds.WalkSpeed == Profile.WalkSpeed && Speeds.JogSpeed == Profile.JogSpeed && Speeds.RunSpeed == Profile.RunSpeed;
    if (Key.Run == LastBoundKey.Run && (Key.RecoveryGeneration < LastBoundKey.RecoveryGeneration ||
        (Key.RecoveryGeneration == LastBoundKey.RecoveryGeneration && Key.BindingRevision <= LastBoundKey.BindingRevision)))
        return false;
    MotionKey = Key;
    SpatialRoot = &Root;
    const auto* Frame = ResolveFrame();
    if (!Frame || !AlignToRadius(*Frame))
    {
        ResetMotionContext();
        return false;
    }
    Speeds = Profile;
    LastBoundKey = Key;
    MaxWalkSpeed = Profile.JogSpeed;
    bAutonomousMovementAllowed = true;
    SetMovementMode(MOVE_Falling);
    return true;
}

FSphericalMotionKey USphericalCharacterMovementComponent::GetMotionKey() const
{
    return ResolveFrame() ? MotionKey : FSphericalMotionKey{};
}

bool USphericalCharacterMovementComponent::SetLocomotionGait(FSphericalMotionKey Key, ESphericalGait Gait)
{
    if (!Key.Run || Key != GetMotionKey() || !SpatialRoot->CanDriveMovement(Key.Run, Key.RecoveryGeneration)) return false;
    switch (Gait)
    {
    case ESphericalGait::Walk: MaxWalkSpeed = Speeds.WalkSpeed; return true;
    case ESphericalGait::Jog: MaxWalkSpeed = Speeds.JogSpeed; return true;
    case ESphericalGait::Run: MaxWalkSpeed = Speeds.RunSpeed; return true;
    }
    return false;
}

bool USphericalCharacterMovementComponent::IsMotionGrounded() const
{
    if (!ResolveFrame()) return false;
    if (IsMovingOnGround())
        return CurrentFloor.IsWalkableFloor() && CurrentFloor.GetDistanceToFloor() <= MAX_FLOOR_DIST;
    if (MovementMode != MOVE_Custom) return false;
    FFindFloorResult Floor;
    FindFloor(UpdatedComponent->GetComponentLocation(), Floor, false);
    return Floor.IsWalkableFloor() && Floor.GetDistanceToFloor() <= MAX_FLOOR_DIST;
}

bool USphericalCharacterMovementComponent::SetAutonomousMovementAllowed(FSphericalMotionKey Key, bool bAllowed)
{
    if (!Key.Run || Key != GetMotionKey() || !SpatialRoot->CanDriveMovement(Key.Run, Key.RecoveryGeneration)) return false;
    bAutonomousMovementAllowed = bAllowed;
    if (!bAllowed) PendingAgentInput = FVector::ZeroVector;
    return true;
}

bool USphericalCharacterMovementComponent::SubmitAgentMove(FSphericalMotionKey Key, FVector WorldIntent)
{
    if (Key != MotionKey || !bAutonomousMovementAllowed || !IsMotionGrounded() || !IsMovingOnGround() ||
        WorldIntent.ContainsNaN() || !CanQueueInput()) return false;
    PendingAgentInput = FVector::VectorPlaneProject(WorldIntent, GetGravityDirection()).GetClampedToMaxSize(1.);
    return true;
}

bool USphericalCharacterMovementComponent::CanQueueInput()
{
    if (!ResolveFrame() || !SpatialRoot->CanDriveMovement(MotionKey.Run, MotionKey.RecoveryGeneration)) return false;
    const auto Serial = SpatialRoot->GetCheckpointParticipant().GetCaptureSerial();
    if (Serial != InputCaptureSerial)
    {
        PendingAgentInput = FVector::ZeroVector;
        ConsumeInputVector();
        InputCaptureSerial = Serial;
    }
    return true;
}

void USphericalCharacterMovementComponent::AddInputVector(FVector WorldVector, bool bForce)
{
    if (!WorldVector.ContainsNaN() && CanQueueInput()) Super::AddInputVector(WorldVector, bForce);
}

void USphericalCharacterMovementComponent::CancelAgentMove(FSphericalMotionKey Key)
{
    if (Key == MotionKey) PendingAgentInput = FVector::ZeroVector;
}

bool USphericalCharacterMovementComponent::BeginPhysicalStep()
{
    const auto* Frame = ResolveFrame();
    if (Frame && !SpatialRoot->CanDriveMovement(MotionKey.Run, MotionKey.RecoveryGeneration))
    {
        PendingAgentInput = FVector::ZeroVector;
        return false;
    }
    if (Frame && AlignToRadius(*Frame)) return true;
    if (MotionKey.Run) ResetMotionContext();
    return false;
}

void USphericalCharacterMovementComponent::ControlledCharacterMove(const FVector& Input, float DeltaSeconds)
{
    if (!BeginPhysicalStep()) return;
    const bool bCurrentInput = InputCaptureSerial == SpatialRoot->GetCheckpointParticipant().GetCaptureSerial();
    FVector Combined = bCurrentInput ? Input : FVector::ZeroVector;
    const bool bUseAgent = bCurrentInput && bAutonomousMovementAllowed && !PendingAgentInput.IsNearlyZero() &&
        IsMovingOnGround() && IsMotionGrounded();
    if (bUseAgent) Combined += PendingAgentInput;
    TGuardValue<bool> ProcessingAgent(bApplyingAgentInput, bUseAgent);
    PendingAgentInput = FVector::ZeroVector;
    Super::ControlledCharacterMove(FVector::VectorPlaneProject(Combined, GetGravityDirection()), DeltaSeconds);
}

FVector USphericalCharacterMovementComponent::GetFallingLateralAcceleration(float DeltaSeconds)
{
    return bApplyingAgentInput ? FVector::ZeroVector : Super::GetFallingLateralAcceleration(DeltaSeconds);
}

void USphericalCharacterMovementComponent::PerformMovement(float DeltaSeconds)
{
    if (!BeginPhysicalStep()) return;
    Super::PerformMovement(DeltaSeconds);
    if (const auto* Current = ResolveFrame()) AlignToRadius(*Current);
}

void USphericalCharacterMovementComponent::ResetMotionContext()
{
    MotionKey = {};
    SpatialRoot.Reset();
    PendingAgentInput = FVector::ZeroVector;
    bAutonomousMovementAllowed = false;
    ConsumeInputVector();
    StopMovementImmediately();
    ClearAccumulatedForces();
    SetMovementMode(MOVE_None);
}
