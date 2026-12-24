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
    void ShowCondition(float DeltaSeconds);
    bool GetAftermathPoints(FVector& TorsoLocation,FVector& HeadLocation) const;
private:
    friend struct FChildPoseChecks;
    UPROPERTY() TObjectPtr<USceneComponent> ChestPivot;
    UPROPERTY() TObjectPtr<USceneComponent> HeadPivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Torso;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Head;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Hips;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> UpperArm[2];
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Forearm[2];
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Hands[2];
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Thighs[2];
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Shins[2];
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Shoes[2];
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Tears[2];
    double BreathSeconds{};
    bool bShowingAftermath{};
    void PlaceLowerBody();
    void PoseUpperBody();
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
