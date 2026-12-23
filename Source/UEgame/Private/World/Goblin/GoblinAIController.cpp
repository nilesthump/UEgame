#include "World/Goblin/GoblinAIController.h"
#include "World/Goblin/GoblinDataMapper.h"

AGoblinAIController::AGoblinAIController(const FObjectInitializer& Init)
    : Super(Init.SetDefaultSubobjectClass<USphericalPathFollowingComponent>(TEXT("PathFollowingComponent")))
{
}

FPathFollowingRequestResult AGoblinAIController::MoveTo(const FAIMoveRequest&,FNavPathSharedPtr*)
{
    return FPathFollowingRequestResult();
}

USphericalPathFollowingComponent* AGoblinAIController::Follower() const
{
    return CastChecked<USphericalPathFollowingComponent>(GetPathFollowingComponent());
}

bool AGoblinAIController::IsFollowing(uint64 Goal) const
{
    return Active.goal==Goal && Request.IsValid() && Request==Follower()->GetCurrentRequestId() &&
        Follower()->GetStatus()!=EPathFollowingStatus::Idle;
}

void AGoblinAIController::Retire()
{
    auto* Path=Follower();
    const auto Id=Request;
    Path->OnRequestFinished.Remove(Observer);
    Observer.Reset();
    Request=FAIRequestID::InvalidRequest;
    Active={};
    if (Id.IsValid() && Path->GetCurrentRequestId()==Id && Path->GetStatus()!=EPathFollowingStatus::Idle)
        Path->AbortMove(*this,FPathFollowingResultFlags::ForcedScript,Id,EPathFollowingVelocityMode::Keep);
}

bool AGoblinAIController::Follow(USphericalNavigationComponent& Nav,USphericalCharacterMovementComponent& Move,
    const FSphericalRoute& Route)
{
    Retire();
    const auto K=Move.GetMotionKey();
    auto* Path=Follower();
    const auto Id=Path->RequestSphericalRoute(Nav,Move,K,Route,12.f);
    // A synchronously completed request no longer owns a path.
    if (!Id.IsValid() || Id!=Path->GetCurrentRequestId() || Path->GetStatus()==EPathFollowingStatus::Idle)
    {
        Nav.ReleaseRoute(Route);
        return false;
    }
    Request=Id;
    Active=FGoblinDataMapper::Receipt(K,Route);
    Observer=Path->OnRequestFinished.AddWeakLambda(this,
        [this,Token=Active](FAIRequestID Completed,const FPathFollowingResult&)
        {
            if (Completed!=Request || !experiment::GoblinRules::MatchesRoute(Active,Token)) return;
            Request=FAIRequestID::InvalidRequest;
            Active={};
        });
    return true;
}
