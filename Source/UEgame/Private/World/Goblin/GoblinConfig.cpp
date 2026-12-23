#include "World/Goblin/GoblinConfig.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UGoblinConfig::UGoblinConfig()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Head(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
    Sphere=Head.Object;
    Cylinder=Body.Object;
    Material=Surface.Object;
    Speeds.WalkSpeed=115;
    Speeds.JogSpeed=280;
}

bool UGoblinConfig::ValidateValues() const
{
    for (double Value : {RingMeters,LeaveMeters,DiscoveryMeters,FirstStrikeSeconds,AttackIntervalSeconds,ClubReachCm,PunchReachCm,
        PunchLengthCm,FistRadiusCm,PunchWindupSeconds,PunchActiveSeconds,PunchRecoverySeconds,PickupReachCm,
        ProgressMeters,StallSeconds,RetrySeconds,RepathSeconds,RepathDistanceCm,FaceDegreesPerSecond,AimToleranceDegrees})
        if (!FMath::IsFinite(Value) || Value<=0.) return false;
    return Revision>0 && !EventMeters.ContainsNaN() && RingMeters>=3 && LeaveMeters>RingMeters &&
        FMath::IsFinite(InitialSpacingSeconds) && InitialSpacingSeconds>=0 && PunchLengthCm>40 &&
        PunchReachCm>92 && PunchReachCm<=PunchLengthCm+FistRadiusCm+22 && ClubReachCm>120 &&
        PickupReachCm>120 && AimToleranceDegrees<90 && IsValid(Sphere) && IsValid(Cylinder) && IsValid(Material);
}
