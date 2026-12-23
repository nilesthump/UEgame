#pragma once
#include "Engine/DataAsset.h"
#include "World/Movement/SphericalCharacterMovementComponent.h"
#include "GoblinConfig.generated.h"

class UStaticMesh;
class UMaterialInterface;

UCLASS()
class UGoblinConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    UGoblinConfig();
    UPROPERTY(EditDefaultsOnly) int64 Revision=1;
    UPROPERTY(EditDefaultsOnly) FVector2D EventMeters=FVector2D(17,2);
    UPROPERTY(EditDefaultsOnly) double RingMeters=7;
    UPROPERTY(EditDefaultsOnly) double LeaveMeters=25;
    UPROPERTY(EditDefaultsOnly) double DiscoveryMeters=14;
    UPROPERTY(EditDefaultsOnly) FSphericalLocomotionProfile Speeds;
    UPROPERTY(EditDefaultsOnly) double FirstStrikeSeconds=10;
    UPROPERTY(EditDefaultsOnly) double InitialSpacingSeconds=1.5;
    UPROPERTY(EditDefaultsOnly) double AttackIntervalSeconds=3;
    UPROPERTY(EditDefaultsOnly) double ClubReachCm=146;
    UPROPERTY(EditDefaultsOnly) double PunchReachCm=107;
    UPROPERTY(EditDefaultsOnly) double PunchLengthCm=88;
    UPROPERTY(EditDefaultsOnly) double FistRadiusCm=9;
    UPROPERTY(EditDefaultsOnly) double PunchWindupSeconds=.3;
    UPROPERTY(EditDefaultsOnly) double PunchActiveSeconds=.17;
    UPROPERTY(EditDefaultsOnly) double PunchRecoverySeconds=.38;
    UPROPERTY(EditDefaultsOnly) double PickupReachCm=148;
    UPROPERTY(EditDefaultsOnly) double ProgressMeters=.12;
    UPROPERTY(EditDefaultsOnly) double StallSeconds=2.5;
    UPROPERTY(EditDefaultsOnly) double RetrySeconds=3;
    UPROPERTY(EditDefaultsOnly) double RepathSeconds=.35;
    UPROPERTY(EditDefaultsOnly) double RepathDistanceCm=45;
    UPROPERTY(EditDefaultsOnly) double FaceDegreesPerSecond=420;
    UPROPERTY(EditDefaultsOnly) double AimToleranceDegrees=15;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> Cylinder;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UMaterialInterface> Material;
    bool ValidateValues() const;
};
