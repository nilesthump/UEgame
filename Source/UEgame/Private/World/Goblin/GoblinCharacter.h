#pragma once
#include "GameFramework/Character.h"
#include "GoblinCharacter.generated.h"

class UGoblinBehaviorComponent;
class UUnarmedAttackComponent;
class UExperimentCombatantComponent;
class UGoblinConfig;
class USphericalCharacterMovementComponent;
class AGoblinAIController;
class UStaticMeshComponent;

UCLASS()
class AEncounterChild final : public ACharacter
{
    GENERATED_BODY()
public:
    explicit AEncounterChild(const FObjectInitializer& Init);
    UPROPERTY() TObjectPtr<UExperimentCombatantComponent> Life;
    void ConfigureVisuals(UGoblinConfig& Data);
    void ShowCondition();
    bool GetAftermathPoints(FVector& TorsoLocation,FVector& HeadLocation) const;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Torso;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Head;
    bool bShowingAftermath{};
};

UCLASS()
class AGoblinCharacter final : public ACharacter
{
    GENERATED_BODY()
public:
    explicit AGoblinCharacter(const FObjectInitializer& Init);
    UPROPERTY() TObjectPtr<UExperimentCombatantComponent> Life;
    UPROPERTY() TObjectPtr<UGoblinBehaviorComponent> Behavior;
    UPROPERTY() TObjectPtr<UUnarmedAttackComponent> Punch;
    USphericalCharacterMovementComponent* Motion() const;
    AGoblinAIController* Driver() const;
    void ConfigureVisuals(UGoblinConfig& Data);
    void ShowCondition();
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Torso;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Fist;
};
