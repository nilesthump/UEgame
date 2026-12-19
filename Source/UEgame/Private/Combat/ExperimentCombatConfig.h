#pragma once
#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "ExperimentCombatConfig.generated.h"

UCLASS()
class UExperimentCombatConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    UExperimentCombatConfig();
    UPROPERTY(EditDefaultsOnly) int64 Revision = 1;
    UPROPERTY(EditDefaultsOnly) double PlayerHealth = 100;
    UPROPERTY(EditDefaultsOnly) double ChildHealth = 80;
    UPROPERTY(EditDefaultsOnly) double GoblinHealth = 70;
    UPROPERTY(EditDefaultsOnly) double ClubDamage = 20;
    UPROPERTY(EditDefaultsOnly) double PunchDamage = 12;
    UPROPERTY(EditDefaultsOnly) double StaggerSeconds = .4;
    UPROPERTY(EditDefaultsOnly) double LaunchUpCmPerSecond = 780;
    UPROPERTY(EditDefaultsOnly) double LaunchAwayCmPerSecond = 510;
    UPROPERTY(EditDefaultsOnly) double SafeLandingMetersPerSecond = 3;
    UPROPERTY(EditDefaultsOnly) double DamagePerExcessSpeed = 6;
    UPROPERTY(EditDefaultsOnly) double SwordLengthCm = 125;
    UPROPERTY(EditDefaultsOnly) double SwordRadiusCm = 4;
    UPROPERTY(EditDefaultsOnly) double ClubLengthCm = 100;
    UPROPERTY(EditDefaultsOnly) double ClubRadiusCm = 8;
    UPROPERTY(EditDefaultsOnly) double GripForwardCm = 32;
    UPROPERTY(EditDefaultsOnly) double HalfArcDegrees = 72;
    UPROPERTY(EditDefaultsOnly) double SwordSeconds = .32;
    UPROPERTY(EditDefaultsOnly) double ClubSeconds = .54;
    UPROPERTY(EditDefaultsOnly) double ClubWindupSeconds = .36;
    UPROPERTY(EditDefaultsOnly) double ClubRecoverySeconds = .32;
    UPROPERTY(EditDefaultsOnly) double MuzzleForwardCm = 60;
    UPROPERTY(EditDefaultsOnly) double MuzzleHeightCm = 32;
    UPROPERTY(EditDefaultsOnly) double ProjectileRadiusCm = 9;
    UPROPERTY(EditDefaultsOnly) double ProjectileSpeedCmPerSecond = 2600;
    UPROPERTY(EditDefaultsOnly) double ProjectileRangeMeters = 45;
    UPROPERTY(EditDefaultsOnly) double ExplosionRadiusCm = 185;
    UPROPERTY(EditDefaultsOnly) double DirectedHalfAngleDegrees = 25;
    UPROPERTY(EditDefaultsOnly) double ChordErrorCm = .15;
    UPROPERTY(EditDefaultsOnly) double ContactToleranceCm = .02;
    UPROPERTY(EditDefaultsOnly) double MaximumSubstepSeconds = .008;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> BladeMesh;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> ClubMesh;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> FireMesh;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> RockMesh;
    bool ValidateValues() const;
};
