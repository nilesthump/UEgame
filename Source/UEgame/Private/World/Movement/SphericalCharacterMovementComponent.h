#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "SphericalCharacterMovementComponent.generated.h"

class ASphericalWorldRoot;
namespace experiment { struct SphericalFrame; }

struct FSphericalMotionKey
{
    // Reassigning this actor, including to a different entity, advances BindingRevision.
    uint64 Run{}, Entity{}, BindingRevision{}, SpatialRevision{}, RecoveryGeneration{};
    bool operator==(const FSphericalMotionKey&) const = default;
};

UENUM()
enum class ESphericalGait : uint8 { Walk, Jog, Run };

USTRUCT()
struct FSphericalLocomotionProfile
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, meta=(Units="cm/s")) float WalkSpeed = 180.f;
    UPROPERTY(EditAnywhere, meta=(Units="cm/s")) float JogSpeed = 350.f;
    UPROPERTY(EditAnywhere, meta=(Units="cm/s")) float RunSpeed = 600.f;
};

UCLASS()
class USphericalCharacterMovementComponent : public UCharacterMovementComponent
{
    GENERATED_BODY()
public:
    USphericalCharacterMovementComponent();
    bool BindMotionContext(FSphericalMotionKey Key, ASphericalWorldRoot& Root,
        const FSphericalLocomotionProfile& Profile = {});
    FSphericalMotionKey GetMotionKey() const;
    bool SetLocomotionGait(FSphericalMotionKey Key, ESphericalGait Gait);
    bool IsMotionGrounded() const;
    bool SetAutonomousMovementAllowed(FSphericalMotionKey Key, bool bAllowed);
    bool SubmitAgentMove(FSphericalMotionKey Key, FVector WorldIntent);
    virtual void AddInputVector(FVector WorldVector, bool bForce = false) override;
    void CancelAgentMove(FSphericalMotionKey Key);
    void ResetMotionContext();
protected:
    bool BeginPhysicalStep();
    virtual void ControlledCharacterMove(const FVector& Input, float DeltaSeconds) override;
    virtual void PerformMovement(float DeltaSeconds) override;
    virtual FVector GetFallingLateralAcceleration(float DeltaSeconds) override;
private:
    friend class FGoblinCheckpointParticipant;
    TWeakObjectPtr<ASphericalWorldRoot> SpatialRoot;
    FSphericalLocomotionProfile Speeds;
    FSphericalMotionKey MotionKey;
    FSphericalMotionKey LastBoundKey;
    FVector PendingAgentInput = FVector::ZeroVector;
    uint64 InputCaptureSerial = 0;
    bool bAutonomousMovementAllowed = false;
    bool bApplyingAgentInput = false;
    const experiment::SphericalFrame* ResolveFrame() const;
    bool AlignToRadius(const experiment::SphericalFrame& Frame);
    bool CanQueueInput();

    // Default path-following requests carry no entity, run or binding identity.
    // The spherical follower submits its equivalent intent through SubmitAgentMove.
    virtual void RequestPathMove(const FVector& MoveInput) override final {}
    virtual void RequestDirectMove(const FVector& MoveVelocity, bool bForceMaxSpeed) override final {}
};
