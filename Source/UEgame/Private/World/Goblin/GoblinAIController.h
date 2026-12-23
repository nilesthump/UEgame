#pragma once
#include "AIController.h"
#include "World/Navigation/SphericalPathFollowingComponent.h"
#include "experiment/Goblin/GoblinRules.h"
#include "GoblinAIController.generated.h"

UCLASS()
class AGoblinAIController final : public AAIController
{
    GENERATED_BODY()
public:
    explicit AGoblinAIController(const FObjectInitializer& Init);
    virtual FPathFollowingRequestResult MoveTo(const FAIMoveRequest&,FNavPathSharedPtr*) override;
    virtual void UpdateControlRotation(float,bool) override {}
    USphericalPathFollowingComponent* Follower() const;
    bool Follow(USphericalNavigationComponent& Nav,USphericalCharacterMovementComponent& Move,const FSphericalRoute& Route);
    void Retire();
    bool IsFollowing(uint64 Goal) const;
private:
    experiment::GoblinRouteKey Active;
    FAIRequestID Request=FAIRequestID::InvalidRequest;
    FDelegateHandle Observer;
};
