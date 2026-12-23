#pragma once
#include "World/Player/PlayerCombatInput.h"
#include "Combat/CombatContactSampler.h"
#include "Combat/WeaponCutProgress.h"
#include "experiment/Combat/LatitudeTrajectory.h"

class AExperimentWeapon;
class UExperimentCombatantComponent;
class ACharacter;
class UPrimitiveComponent;

struct FCombatNpcBinding
{
    FSphericalMotionKey Key;
    ACharacter* Character{};
    uint64 ClubEntity{};
};
struct FCombatStoryBinding
{
    FSphericalMotionKey Key;
    UPrimitiveComponent* Contact{};
};
struct FCombatExecution
{
    experiment::ExperimentMoment Occurred;
    uint64 Action{};
    experiment::ActionKind Kind{};
    bool bDirected{};
    experiment::diagnostics::InputKey Input;
};
struct FCombatBatch
{
    TArray<FCombatExecution> Executions;
    experiment::EncounterSnapshot Encounter;
};

struct FCombatTarget
{
    FSphericalMotionKey Key;
    uint64 Revision{};
    bool operator==(const FCombatTarget&) const = default;
};

struct FCombatEncounterPort
{
    // Encounter owns the single final target, including immediate disengagement.
    TFunction<FCombatTarget()> Current;
    TFunction<void(const FCombatExecution&)> OnDirected;
    TFunction<bool(FSphericalMotionKey,FCombatTarget,FVector,experiment::DodgeThreatKind)> CanStart;
    TFunction<void(FSphericalMotionKey,FCombatTarget,experiment::DodgeThreatKind,bool)> Resolved;
};

struct FCombatUnarmedPort
{
    TWeakObjectPtr<UActorComponent> Component;
    TFunction<bool(experiment::CombatActionKey,FVector,uint64)> TryStart;
    TFunction<ECombatAttackPhase()> Phase;
    TFunction<uint64()> TargetRevision;
    TFunction<double()> PhaseRemaining;
    TFunction<TOptional<experiment::ActiveAttack>()> Capture;
    TFunction<FCombatSegment(FVector,double)> Sample;
    TFunction<double(double)> TravelBound;
    TFunction<void(experiment::CombatEntityKey)> CommitHit;
    TFunction<void(double)> Advance;
    TFunction<void()> Cancel;
};

struct FCombatSupportSample
{
    FSphericalMotionKey Key;
    FCombatSegment Begin, End; // world-space capsule axes and radii, in cm
    TWeakObjectPtr<UPrimitiveComponent> Support;
};

struct FCombatWoodQuery
{
    uint64 Run{}, Recovery{}, Step{}, Group{};
    experiment::CombatActionKey Action;
    experiment::LatitudeLaunch Launch;
    double Seconds{}, StartMeters{}, EndMeters{}, RadiusCm{}, ToleranceCm{};
    TArray<FCombatSupportSample> Bodies;
};
struct FCombatWoodHit
{
    experiment::material::GeometryKey Geometry;
    uint64 Component{};
    double DistanceMeters{};
};
struct FCombatIgnition
{
    experiment::CombatActionKey Action;
    uint64 ProjectileEntity{};
    FVector Center{};
    double RadiusCm{};
};

struct FCombatEnvironmentSpan
{
    uint64 Run{}, Recovery{}, Step{}, Group{};
    double Seconds{};
    FCombatSegment SwordStart, SwordEnd;
    FWeaponCutProgress* Cut{};
    TArray<FCombatIgnition> Ignitions;
    bool bVertical{};
    FVector LockedForward{};
    TArray<FCombatSupportSample> Bodies;
};
struct FCombatEnvironmentPort
{
    double CutLimitCm{};
    // A08/A09 prepare one common prefix. Rejection leaves the last committed
    // pose and cut ledger intact. The driver advances no unaccepted suffix.
    // Zero for a positive interval with a live blade means blocked at the
    // start. Abort that preview, retire the swing and sample the interval again.
    // A failed query returns no value, never a zero-length accepted prefix.
    TFunction<TOptional<double>(const FCombatEnvironmentSpan&)> PreparePrefix;
    TFunction<bool(const FCombatEnvironmentSpan&)> CommitPrefix;
    TFunction<void()> AbortPrefix;
    // Only verified contacts on the previewed wood path. Grass is non-blocking.
    TFunction<bool(const FCombatWoodQuery&,TArray<FCombatWoodHit>&)> QueryWood;
};

struct FCombatWorldBindings
{
    FSphericalMotionKey PlayerKey;
    uint64 SwordEntity{};
    TArray<FCombatNpcBinding> Participants;
    TFunction<uint64()> ReserveProjectile;
    TFunction<bool(const FCombatBatch&)> CommitBatch;
    TFunction<bool()> Gameplay;
    TFunction<std::optional<experiment::ExperimentMoment>()> Clock;
    TFunction<bool(const FPlayerAttackIntent&)> IsIntentCurrent;
    FCombatEncounterPort Encounter;
    FCombatEnvironmentPort Environment;
    bool bRevisit{};
    TArray<FCombatStoryBinding> Stories;
    TFunction<bool()> IsRescueClosed;
};

struct FCombatMember
{
    FSphericalMotionKey Key;
    TWeakObjectPtr<ACharacter> Character;
    TWeakObjectPtr<UExperimentCombatantComponent> Vital;
    TWeakObjectPtr<AExperimentWeapon> Weapon;
    uint64 LastAction{};
    FCombatSegment Previous, Current;
    FCombatUnarmedPort Unarmed;
    bool bStory{};
    TWeakObjectPtr<UPrimitiveComponent> StoryContact;
    FTransform StoryTransform=FTransform::Identity;
};
