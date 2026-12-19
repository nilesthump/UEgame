#include "World/Goblin/GoblinBehaviorComponent.h"
#include "World/Goblin/GoblinAIController.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Goblin/GoblinConfig.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

experiment::PickupPath UGoblinBehaviorComponent::Approach(FVector Center,double Offset,bool bPickup,double Now)
{
    using Result=experiment::PickupPath;
    auto* Controller=Agent->Driver();
    auto* Move=Agent->Motion();
    const auto Key=Agent->Life->GetBinding();
    if (!Controller || !Nav->AllowsNavigationMove()) return Result::Unknown;
    const auto Map=Nav->GetBinding();
    const bool Same=bPickup==bClubGoal;
    const bool Live=Same && Controller->IsFollowing(Cursor.GoalRevision);
    if (Live && (Now<CheckAt || FVector::DistSquared(RouteAnchor,Center)<FMath::Square(Data->RepathDistanceCm)))
        return Result::Reachable;
    if (Same && Now<CheckAt) return Result::Unknown;
    if (Cursor.GoalRevision==MAX_uint64) return Result::Unknown;

    Halt();
    CheckAt=Now+Data->RepathSeconds;
    RouteAnchor=Center;
    bClubGoal=bPickup;
    ++Cursor.GoalRevision;
    const FVector Sphere=Nav->GetSphereCenterCm();
    const FVector Up=(Center-Sphere).GetSafeNormal();
    const FVector Origin=Agent->GetActorLocation();
    const FVector Start=Origin-Agent->GetActorUpVector()*Agent->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector Side=FVector::VectorPlaneProject(Origin-Center,Up).GetSafeNormal();
    bool Pending=false;
    // Query standing capsule positions around the target. A route to its
    // center would run through the occupied capsule and fail real clearance.
    for (double Angle : {0.,44.,-44.,82.,-82.})
    {
        const FVector Near=Center+Offset*Side.RotateAngleAxis(Angle,Up);
        const FVector LocalUp=(Near-Sphere).GetSafeNormal();
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByObjectType(Floor,Near+LocalUp*130.,Near-LocalUp*230.,
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(GoblinGoal),false,Agent.Get())))
            continue;
        FSphericalRoute Route;
        const auto Status=Nav->FindRoute(Map,Key.Entity,1,Cursor.GoalRevision,Start,Floor.ImpactPoint,Route,Agent.Get());
        if (Status==ESphericalNavResult::PendingBuild) { Pending=true; continue; }
        if (Status==ESphericalNavResult::NoPath) continue;
        if (Status!=ESphericalNavResult::Ready) return Result::Unknown;
        if (!Move->SetAutonomousMovementAllowed(Key,true))
        {
            Nav->ReleaseRoute(Route);
            return Result::Unknown;
        }
        if (Controller->Follow(*Nav.Get(),*Move,Route)) return Result::Reachable;
        Move->SetAutonomousMovementAllowed(Key,false);
        return Result::Unknown;
    }
    return Pending ? Result::PendingBuild : Result::NoPath;
}
