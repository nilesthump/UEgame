#pragma once
#include "Navigation/PathFollowingComponent.h"
#include "World/Movement/SphericalCharacterMovementComponent.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "SphericalPathFollowingComponent.generated.h"

UCLASS()
class USphericalPathFollowingComponent final : public UPathFollowingComponent
{
    GENERATED_BODY()
public:
    FAIRequestID RequestSphericalRoute(USphericalNavigationComponent& Nav, USphericalCharacterMovementComponent& Move,
        FSphericalMotionKey Key, const FSphericalRoute& Route, float AcceptanceCm);
    bool HasReachedWorldGoal(const USphericalNavigationComponent& Nav, const USphericalCharacterMovementComponent& Move,
        FSphericalMotionKey Key, FVector WorldGoal, float AcceptanceCm) const;
    FAIRequestID RequestMove(const FAIMoveRequest&, FNavPathSharedPtr) override { return FAIRequestID::InvalidRequest; }
    void PauseMove(FAIRequestID Id, EPathFollowingVelocityMode Mode) override;
    void ResumeMove(FAIRequestID Id) override;
    void OnPathFinished(const FPathFollowingResult& Result) override;
protected:
    void FollowPathSegment(float DeltaTime) override;
    void UpdatePathSegment() override;
    void SetMoveSegment(int32) override {}
    bool ShouldStopMovementOnPathFinished() const override { return false; }
    void UpdateMoveFocus() override {}
private:
    TWeakObjectPtr<USphericalNavigationComponent> Navigation;
    TWeakObjectPtr<USphericalCharacterMovementComponent> Movement;
    FSphericalMotionKey Motion;
    FSphericalRoute Active;
    FDelegateHandle InvalidationObserver;
    uint64 RequestSerial{}, CaptureSerial{};
    int32 Cursor{};
    float RadiusCm{};
    FVector LastProgressFeet;
    double LastTickSeconds{}, NoProgressSeconds{};
    bool Feet(const USphericalNavigationComponent& Nav,const USphericalCharacterMovementComponent& Move,
              FVector& FeetWorld) const;
    void OnWorldPathEvent(FNavigationPath* Path,ENavPathEvent::Type Event);
};
