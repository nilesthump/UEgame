#pragma once
#include "Components/ActorComponent.h"
#include "Combat/CombatWorldBindings.h"
#include "experiment/Goblin/GoblinRules.h"
#include "GoblinBehaviorComponent.generated.h"

class AGoblinCharacter;
class UGoblinConfig;
class USphericalNavigationComponent;
class UExperimentCombatWorldComponent;

struct FGoblinBehaviorState
{
    experiment::GoblinPickupCursor Pickup;
    experiment::GoblinCadence Cadence;
    uint64 GoalRevision{};
};

// Called once by Encounter in stable entity order, never from CombatWorld's
// request-resolution callback. Movement and swing clocks remain with their owners.
UCLASS()
class UGoblinBehaviorComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    void Bind(AGoblinCharacter& OwnerPawn,UGoblinConfig& Config,USphericalNavigationComponent& Navigation,
        UExperimentCombatWorldComponent& Combat);
    void Decide(ACharacter* Target,bool bChasingPlayer,double Now,float Dt);
    void Retire();
    bool CanStart(const ACharacter& Target,FVector Aim,experiment::DodgeThreatKind Kind,double Now) const;
    void Resolved(experiment::DodgeThreatKind Kind,bool bAccepted,double Now);
    const FGoblinBehaviorState& State() const { return Cursor; }
private:
    friend class FGoblinCheckpointParticipant;
    friend class UEncounterBehaviorComponent;
    FGoblinBehaviorState Cursor;
    TWeakObjectPtr<AGoblinCharacter> Agent;
    TWeakObjectPtr<UGoblinConfig> Data;
    TWeakObjectPtr<USphericalNavigationComponent> Nav;
    TWeakObjectPtr<UExperimentCombatWorldComponent> WorldCombat;
    FVector RouteAnchor{};
    bool bClubGoal{};
    double CheckAt{};
    uint64 LastMap{};
    void Halt();
    experiment::PickupPath Approach(FVector Center,double Offset,bool bPickup,double Now);
    bool Reach(const ACharacter& Target,bool bPunch) const;
    void Turn(FVector To,float Dt);
};
