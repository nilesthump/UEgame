#include "Combat/ExperimentCombatConfig.h"
#include "UObject/ConstructorHelpers.h"

UExperimentCombatConfig::UExperimentCombatConfig()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    BladeMesh=ClubMesh=Cube.Object;
    FireMesh=RockMesh=Sphere.Object;
}

bool UExperimentCombatConfig::ValidateValues() const
{
    for (const double V:{PlayerHealth,ChildHealth,GoblinHealth,ClubDamage,PunchDamage,StaggerSeconds,
        LaunchUpCmPerSecond,LaunchAwayCmPerSecond,DamagePerExcessSpeed,SwordLengthCm,SwordRadiusCm,
        ClubLengthCm,ClubRadiusCm,GripForwardCm,HalfArcDegrees,SwordSeconds,ClubSeconds,
        ClubWindupSeconds,ClubRecoverySeconds,MuzzleForwardCm,
        ProjectileRadiusCm,ProjectileSpeedCmPerSecond,ProjectileRangeMeters,ExplosionRadiusCm,
        DirectedHalfAngleDegrees,ChordErrorCm,ContactToleranceCm,MaximumSubstepSeconds})
        if (!FMath::IsFinite(V) || V<=0) return false;
    return Revision>0 && IsValid(BladeMesh) && IsValid(ClubMesh) && IsValid(FireMesh) && IsValid(RockMesh) &&
        FMath::IsFinite(SafeLandingMetersPerSecond) && SafeLandingMetersPerSecond>=0 && FMath::IsFinite(MuzzleHeightCm) &&
        FMath::Max(ClubDamage,PunchDamage)*2<FMath::Min(PlayerHealth,ChildHealth) &&
        HalfArcDegrees<180 && DirectedHalfAngleDegrees<=180 && ExplosionRadiusCm>=ProjectileRadiusCm &&
        ChordErrorCm<FMath::Min3(ProjectileRadiusCm,ClubRadiusCm,SwordRadiusCm) &&
        ContactToleranceCm<=ChordErrorCm && MaximumSubstepSeconds<=FMath::Min(SwordSeconds,ClubSeconds);
}
