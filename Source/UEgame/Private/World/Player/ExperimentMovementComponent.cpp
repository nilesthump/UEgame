#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/PlayerDataMapper.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

namespace
{
double DistanceToSweptCapsuleAxis(FVector Start,FVector End,FVector VerticalHalfAxis,const FPlayerThreatSweep& Sweep)
{
    // Sweeping the capsule's centre segment produces a rectangle. Test its two
    // faces, perimeter and end caps before inflating by the capsule and attack radii.
    if (VerticalHalfAxis.IsNearlyZero()) {
        FVector Body,Attack;
        FMath::SegmentDistToSegmentSafe(Start,End,Sweep.Start,Sweep.End,Body,Attack);
        return FVector::Distance(Body,Attack);
    }
    const FVector Corners[]{Start+VerticalHalfAxis,End+VerticalHalfAxis,End-VerticalHalfAxis,Start-VerticalHalfAxis};
    double BestSquared = TNumericLimits<double>::Max();
    for (int32 I=1; I<=2; ++I) {
        FVector Hit,Normal;
        if (FMath::SegmentTriangleIntersection(Sweep.Start,Sweep.End,Corners[0],Corners[I],Corners[I+1],Hit,Normal)) return 0.;
        for (const FVector& P : {Sweep.Start,Sweep.End})
            BestSquared = FMath::Min(BestSquared,FVector::DistSquared(P,
                FMath::ClosestPointOnTriangleToPoint(P,Corners[0],Corners[I],Corners[I+1])));
    }
    for (int32 I=0; I<4; ++I) {
        FVector Body,Attack;
        FMath::SegmentDistToSegmentSafe(Corners[I],Corners[(I+1)%4],Sweep.Start,Sweep.End,Body,Attack);
        BestSquared = FMath::Min(BestSquared,FVector::DistSquared(Body,Attack));
    }
    return FMath::Sqrt(BestSquared);
}
}

bool UExperimentMovementComponent::TryCommitDodge(FSphericalMotionKey Key, const FPlayerCombatSnapshot& State,
    const UExperimentPlayerConfig& Config, FVector Forward, FPlayerOccurrence Occurred)
{
    if (!Key.Run || Key != GetMotionKey() || !Occurred.Order || !FMath::IsFinite(Occurred.Seconds) ||
        !State.bAlive || !State.bComplete || !BeginPhysicalStep()) return false;
    const FVector Up = -GetGravityDirection();
    Forward = FPlayerDataMapper::Tangent(Forward,Up,UpdatedComponent->GetForwardVector());
    TArray<experiment::DodgeThreat> Threats;
    for (const auto& T : State.ActiveSweeps)
    {
        if (T.Threat.run != Key.Run || T.Start.ContainsNaN() || T.End.ContainsNaN() ||
            !FMath::IsFinite(T.RadiusCm) || T.RadiusCm < 0) return false;
        Threats.Add(T.Threat);
    }
    const auto Params = FPlayerDataMapper::DodgeParameters(Config);
    experiment::DodgeCandidate Candidates[8]{{FSphericalDataMapper::Direction(Forward),true,false,0,0}};
    experiment::DodgeSnapshot Snapshot{IsMotionGrounded(),State.bStaggered,State.bComplete,
        {Threats.GetData(), static_cast<size_t>(Threats.Num())},{Candidates,1}};
    const auto Preliminary = experiment::DodgeRules::Evaluate(Snapshot,Params);
    if (!Preliminary.direction) return false;
    const FVector Start = UpdatedComponent->GetComponentLocation();
    const auto* Capsule = CharacterOwner->GetCapsuleComponent();
    const auto Query = FCollisionQueryParams(SCENE_QUERY_STAT(PlayerDodge),false,CharacterOwner);
    const double Distance = Preliminary.motion.meters*100.;
    constexpr double Angles[]{0,-45,45,-90,90,-135,135,180};
    for (unsigned I=0; I<UE_ARRAY_COUNT(Angles); ++I)
    {
        const FVector Direction = Forward.RotateAngleAxis(Angles[I],Up);
        const FVector End = Start + Direction*Distance;
        FHitResult Hit;
        const bool Block = GetWorld()->SweepSingleByProfile(Hit,Start,End,UpdatedComponent->GetComponentQuat(),
            Capsule->GetCollisionProfileName(),Capsule->GetCollisionShape(),Query);
        double Separation = State.ActiveSweeps.IsEmpty() ? 0. : TNumericLimits<double>::Max();
        bool bCrosses = false;
        for (const auto& T : State.ActiveSweeps)
        {
            const auto Radius = Capsule->GetScaledCapsuleRadius();
            const double Gap = DistanceToSweptCapsuleAxis(Start,End,Up*(Capsule->GetScaledCapsuleHalfHeight()-Radius),T)
                - Radius - T.RadiusCm;
            bCrosses |= Gap <= 0;
            Separation = FMath::Min(Separation,FMath::Max(Gap,0.)/100.);
        }
        Candidates[I] = {FSphericalDataMapper::Direction(Direction),!Block,bCrosses,Separation,I};
    }
    Snapshot.candidates = Candidates;
    const auto Decision = experiment::DodgeRules::Evaluate(Snapshot,Params);
    if (Decision.outcome != experiment::DodgeOutcome::Roll && Decision.outcome != experiment::DodgeOutcome::Quickstep)
        return false;
    Dodge = {Key,++NextDodge,Occurred,Occurred.Seconds + Decision.motion.protectedSeconds,
        Decision.direction ? Distance : 0.,Distance / Decision.motion.movementSeconds,
        Decision.direction ? FSphericalDataMapper::ToVector(*Decision.direction) : FVector::ZeroVector};
    StopMovementImmediately();
    if (Dodge.RemainingCm > 0) SetMovementMode(MOVE_Custom,1);
    else if (MovementMode == MOVE_Custom) SetMovementMode(MOVE_Walking);
    return true;
}

FPlayerDodgeProtection UExperimentMovementComponent::CaptureDodgeProtection(
    FSphericalMotionKey Key,FPlayerOccurrence Occurred) const
{
    const bool bCurrent = Key.Run && Key == GetMotionKey() && Key == Dodge.Key && Occurred.Order &&
        FMath::IsFinite(Occurred.Seconds) && Dodge.Serial;
    const bool bAfterStart = Occurred.Seconds > Dodge.Started.Seconds ||
        (Occurred.Seconds == Dodge.Started.Seconds && Occurred.Order >= Dodge.Started.Order);
    return {Key,Occurred,bCurrent ? Dodge.Serial : 0,
        bCurrent && bAfterStart && Occurred.Seconds < Dodge.WindowEnd};
}

void UExperimentMovementComponent::PhysCustom(float DeltaSeconds,int32 Iterations)
{
    if (CustomMovementMode != 1) { Super::PhysCustom(DeltaSeconds,Iterations); return; }
    const uint64 Serial = Dodge.Serial;
    float Time = DeltaSeconds;
    while (Time >= MIN_TICK_TIME && Dodge.Serial == Serial && Dodge.RemainingCm > UE_SMALL_NUMBER)
    {
        if (!BeginPhysicalStep() || Dodge.Key != GetMotionKey()) return;
        const float Step = FMath::Min(Time,1.f/90.f);
        const double Cm = FMath::Min(Dodge.RemainingCm,Dodge.Speed*Step);
        const FVector Direction = FPlayerDataMapper::Tangent(Dodge.Direction,-GetGravityDirection(),UpdatedComponent->GetForwardVector());
        Dodge.Direction = Direction;
        FHitResult Hit;
        SafeMoveUpdatedComponent(Direction*Cm,UpdatedComponent->GetComponentQuat(),true,Hit);
        if (Dodge.Serial != Serial) return;
        Dodge.RemainingCm -= Cm*Hit.Time;
        Velocity = Direction*Dodge.Speed;
        FindFloor(UpdatedComponent->GetComponentLocation(),CurrentFloor,false);
        if (Hit.bBlockingHit || !CurrentFloor.IsWalkableFloor() || CurrentFloor.GetDistanceToFloor() > MaxStepHeight)
        {
            EndDisplacement(Serial);
            return;
        }
        AdjustFloorHeight();
        Time -= Step;
    }
    if (Dodge.RemainingCm <= UE_SMALL_NUMBER) EndDisplacement(Serial);
}

void UExperimentMovementComponent::EndDisplacement(uint64 Serial)
{
    if (Serial != Dodge.Serial) return;
    Dodge.RemainingCm = 0;
    if (MovementMode == MOVE_Custom && CustomMovementMode == 1)
    {
        StopMovementImmediately();
        SetMovementMode(CurrentFloor.IsWalkableFloor() ? MOVE_Walking : MOVE_Falling);
    }
}
void UExperimentMovementComponent::StopVoluntaryMotionForStagger()
{
    EndDisplacement(Dodge.Serial);
    ConsumeInputVector();
    const FVector Down = GetGravityDirection();
    Velocity = Down * FVector::DotProduct(Velocity,Down);
}
void UExperimentMovementComponent::ClearDodge()
{
    EndDisplacement(Dodge.Serial);
    Dodge = {};
}
