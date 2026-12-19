#pragma once
#include "CoreMinimal.h"
#include "Contracts/InputFeedback.h"
#include "World/Movement/SphericalCharacterMovementComponent.h"
#include "experiment/Player/DodgeRules.h"

enum class EPlayerAttack : uint8 { Horizontal, Vertical, Fireball, Rock };
enum class EPlayerInterruption : uint8 { Map, Focus, Stagger, Phase, World };
struct FPlayerOccurrence
{
    double Seconds{};
    uint64 Order{};
};
struct FPlayerAimFrame
{
    FSphericalMotionKey Binding;
    uint64 ViewRevision{}, ViewSerial{}, GameFrame{};
    double WorldSeconds{};
    FVector Origin{}, Direction{};
    bool bFirstPerson{};
};
struct FPlayerAttackIntent
{
    EPlayerAttack Attack{};
    experiment::diagnostics::InputKey Input;
    uint64 SourceOrder{}, ReceivedCycles{};
    FPlayerAimFrame Aim;
};
struct FPlayerLanding
{
    FSphericalMotionKey Binding;
    FPlayerOccurrence Occurred;
    FVector IncomingVelocity{}, Up{}, ImpactPoint{};
};
struct FPlayerThreatSweep
{
    experiment::DodgeThreat Threat;
    FVector Start{}, End{};
    double RadiusCm{};
};
struct FPlayerCombatSnapshot
{
    bool bAlive{}, bStaggered{}, bComplete{};
    TArray<FPlayerThreatSweep> ActiveSweeps;
};
struct FPlayerCombatStatus { bool bAlive{}, bStaggered{}; };
struct FPlayerDodgeProtection
{
    FSphericalMotionKey Binding;
    FPlayerOccurrence Occurred;
    uint64 DodgeSerial{};
    bool bProtected{};
};

// CombatWorld consumes requests after the local player's final camera update.
// Sampling and landing execute on the game thread at the physical occurrence.
DECLARE_DELEGATE_RetVal_OneParam(bool,FConsumePlayerAttack,const FPlayerAttackIntent&);
DECLARE_DELEGATE_RetVal_OneParam(FPlayerCombatSnapshot,FSamplePlayerCombat,const FSphericalMotionKey&);
DECLARE_DELEGATE_RetVal_OneParam(FPlayerCombatStatus,FSamplePlayerStatus,const FSphericalMotionKey&);
DECLARE_DELEGATE_OneParam(FConsumePlayerLanding,const FPlayerLanding&);
