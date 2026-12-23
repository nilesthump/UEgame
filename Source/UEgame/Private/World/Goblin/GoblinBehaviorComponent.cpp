#include "World/Goblin/GoblinBehaviorComponent.h"
#include "World/Goblin/GoblinAIController.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Goblin/UnarmedAttackComponent.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

void UGoblinBehaviorComponent::Bind(AGoblinCharacter& OwnerPawn,UGoblinConfig& Config,
    USphericalNavigationComponent& Navigation,UExperimentCombatWorldComponent& Combat)
{
    Agent=&OwnerPawn;
    Data=&Config;
    Nav=&Navigation;
    WorldCombat=&Combat;
    Cursor.Cadence.nextVertical=(Agent->Life->GetBinding().Entity%2)==0;
}

void UGoblinBehaviorComponent::Halt()
{
    if (!Agent.IsValid()) return;
    if (auto* Controller=Agent->Driver()) Controller->Retire();
    auto* Move=Agent->Motion();
    Move->CancelAgentMove(Agent->Life->GetBinding());
    Move->SetAutonomousMovementAllowed(Agent->Life->GetBinding(),false);
}

void UGoblinBehaviorComponent::Retire()
{
    Halt();
    bClubGoal=false;
    CheckAt=0;
}

void UGoblinBehaviorComponent::Turn(FVector To,float Dt)
{
    const FVector Up=Agent->GetActorUpVector();
    const FVector Facing=Agent->GetActorForwardVector();
    const FVector Desired=FVector::VectorPlaneProject(To,Up).GetSafeNormal();
    if (Desired.IsNearlyZero()) return;
    const double Yaw=FMath::Atan2(Up.Dot(Facing.Cross(Desired)),Facing.Dot(Desired));
    const double Limit=FMath::DegreesToRadians(Data->FaceDegreesPerSecond)*Dt;
    const FQuat FacingRotation=FQuat(Up,FMath::Clamp(Yaw,-Limit,Limit))*Agent->GetActorQuat();
    Agent->Motion()->MoveUpdatedComponent(FVector::ZeroVector,FacingRotation.GetNormalized(),true);
}

bool UGoblinBehaviorComponent::Reach(const ACharacter& Target,bool bPunch) const
{
    const double Range=bPunch ? Data->PunchReachCm : Data->ClubReachCm;
    const FVector From=Agent->GetActorLocation(), To=Target.GetActorLocation();
    if (FVector::DistSquared(From,To)>Range*Range) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(GoblinApproach),false,Agent.Get());
    Query.AddIgnoredActor(&Target);
    return !GetWorld()->SweepTestByChannel(From,To,FQuat::Identity,ECC_Pawn,
        FCollisionShape::MakeSphere(bPunch ? Data->FistRadiusCm : 8.),Query);
}

bool UGoblinBehaviorComponent::CanStart(const ACharacter& Target,FVector Aim,
    experiment::DodgeThreatKind Kind,double Now) const
{
    using namespace experiment;
    const auto* W=WorldCombat->FindWeapon(Agent->Life->GetBinding());
    const bool bPunch=Kind==DodgeThreatKind::Unarmed;
    if (!W || W->ReadWeapon().bDropped!=bPunch || W->Phase()!=ECombatAttackPhase::Idle ||
        Agent->Punch->Phase()!=ECombatAttackPhase::Idle || !Agent->Life->IsAlive() ||
        Agent->Life->IsAirborneAfterParry() || !Agent->Motion()->IsMotionGrounded() ||
        Cursor.Pickup.mode!=(bPunch ? PickupMode::Unarmed : PickupMode::Held) ||
        (!bPunch && (Kind==DodgeThreatKind::Vertical)!=Cursor.Cadence.nextVertical) ||
        Now<Cursor.Cadence.eligibleAt || !Reach(Target,bPunch)) return false;
    const FVector To=Target.GetActorLocation()-Agent->GetActorLocation();
    const FVector Forward=FVector::VectorPlaneProject(To,Agent->GetActorUpVector()).GetSafeNormal();
    const double Cos=FMath::Cos(FMath::DegreesToRadians(Data->AimToleranceDegrees));
    return Aim.Dot(To.GetSafeNormal())>=Cos && Forward.Dot(Agent->GetActorForwardVector())>=Cos;
}

void UGoblinBehaviorComponent::Resolved(experiment::DodgeThreatKind Kind,bool bAccepted,double Now)
{
    if (const auto Next=experiment::GoblinRules::ResolveAttack(Cursor.Cadence,Kind,bAccepted,Now,
        Data->AttackIntervalSeconds)) Cursor.Cadence=*Next;
}

void UGoblinBehaviorComponent::Decide(ACharacter* Target,bool bChasingPlayer,double Now,float Dt)
{
    using namespace experiment;
    auto* Move=Agent->Motion();
    const auto Key=Agent->Life->GetBinding();
    const auto* W=WorldCombat->FindWeapon(Key);
    const auto& Life=Agent->Life->CaptureState();
    const bool Grounded=Move->IsMotionGrounded();
    const bool Busy=W && (W->Phase()!=ECombatAttackPhase::Idle || Agent->Punch->Phase()!=ECombatAttackPhase::Idle);
    if (!W || !Target || !Agent->Life->IsAlive() || Busy || !Grounded || Life.LaunchSerial!=Life.ConsumedLaunch)
    {
        Halt();
        return;
    }
    Move->SetLocomotionGait(Key,bChasingPlayer ? ESphericalGait::Jog : ESphericalGait::Walk);
    const auto& Club=W->ReadWeapon();
    const FVector Origin=Agent->GetActorLocation();
    const double Distance=FVector::Dist(W->GetActorLocation(),Origin);
    const bool ReadyToGrab=Club.bResting && Distance<=Data->PickupReachCm &&
        !GetWorld()->LineTraceTestByObjectType(Origin,W->GetActorLocation(),FCollisionObjectQueryParams::AllObjects,
            FCollisionQueryParams(SCENE_QUERY_STAT(GoblinPickup),true,Agent.Get()));
    const uint64 Published=Nav->GetPublishedRevision();
    if (Published) LastMap=Published;
    if (!LastMap) { Halt(); return; }
    PickupPath Route=PickupPath::Unknown;
    const auto& Prior=Cursor.Pickup;
    const bool Recheck=Prior.mode!=PickupMode::Unarmed || Now>=Prior.retryAt ||
        (Published && Prior.obstacleRevision!=Published);
    if (Club.bDropped && Recheck)
    {
        if (ReadyToGrab) Route=PickupPath::Reachable;
        else if (!Published) Route=PickupPath::PendingBuild;
        else Route=Approach(W->GetActorLocation(),70.,true,Now);
    }
    const auto Next=GoblinRules::EvaluatePickupProgress(Prior,{Now,Distance/100.,Data->ProgressMeters,
        Data->StallSeconds,Data->RetrySeconds,LastMap,Route,!Club.bDropped,true});
    if (!Next) { Halt(); return; }
    Cursor.Pickup=*Next;
    const bool Punch=Cursor.Pickup.mode==PickupMode::Unarmed;
    const FVector Toward=Target->GetActorLocation()-Origin;
    const auto Plan=GoblinRules::EvaluateBehavior({true,Grounded,Busy,true,Life.LaunchSerial,Life.ConsumedLaunch,
        Cursor.Pickup.mode,ReadyToGrab,Reach(*Target,Punch),Now,Cursor.Cadence});
    if (!Plan) { Halt(); return; }
    if (Plan->action==GoblinAction::ApproachClub)
    {
        if (Route!=PickupPath::Reachable) Halt();
        else Turn(W->GetActorLocation()-Origin,Dt);
        return;
    }
    if (bClubGoal) Retire();
    if (Plan->action==GoblinAction::Pickup)
    {
        Halt();
        if (WorldCombat->RequestPickup(Key,Data->PickupReachCm) && !W->ReadWeapon().bDropped)
        {
            const auto Attempt=Cursor.Pickup.attempt;
            Cursor.Pickup={};
            Cursor.Pickup.attempt=Attempt;
        }
        return;
    }
    Turn(Toward,Dt);
    if (Plan->action==GoblinAction::Pursue)
    {
        if (!Published || Approach(Target->GetActorLocation(),Punch ? 86. : 115.,false,Now)!=PickupPath::Reachable)
            Halt();
        return;
    }
    Halt();
    const auto Aim=Toward.GetSafeNormal();
    if (Plan->action==GoblinAction::Strike && CanStart(*Target,Aim,Plan->kind,Now))
        WorldCombat->RequestNpcAttack(Key,Aim,Plan->kind);
}
