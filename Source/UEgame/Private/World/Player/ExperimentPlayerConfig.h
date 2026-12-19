#pragma once
#include "Engine/DataAsset.h"
#include "World/Movement/SphericalCharacterMovementComponent.h"
#include "ExperimentPlayerConfig.generated.h"

class UInputAction;
class UInputMappingContext;

UCLASS()
class UExperimentPlayerConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,meta=(ClampMin="1")) int64 CheckpointRevision = 1;
    UPROPERTY(EditAnywhere) TObjectPtr<UInputMappingContext> Gameplay;
    UPROPERTY(EditAnywhere) TObjectPtr<UInputMappingContext> MapInspect;
    UPROPERTY(EditAnywhere) TMap<FName,TObjectPtr<UInputAction>> Actions;
    UPROPERTY(EditAnywhere) FSphericalLocomotionProfile Locomotion;
    UPROPERTY(EditAnywhere) float WalkEnter = .38f;
    UPROPERTY(EditAnywhere) float JogEnter = .52f;
    UPROPERTY(EditAnywhere) float MouseDegrees = .18f;
    UPROPERTY(EditAnywhere) float StickDegreesPerSecond = 145.f;
    UPROPERTY(EditAnywhere) float MaxPitchDegrees = 80.f;
    UPROPERTY(EditAnywhere) float ArmLengthCm = 320.f;
    UPROPERTY(EditAnywhere) float EyeHeightCm = 60.f;
    UPROPERTY(EditAnywhere) float EyeProbeCm = 8.f;
    UPROPERTY(EditAnywhere) float QuickstepCm = 210.f;
    UPROPERTY(EditAnywhere) float QuickstepSeconds = .19f;
    UPROPERTY(EditAnywhere) float QuickstepProtection = .17f;
    UPROPERTY(EditAnywhere) float RollCm = 300.f;
    UPROPERTY(EditAnywhere) float RollSeconds = .34f;
    UPROPERTY(EditAnywhere) float RollProtection = .27f;
    bool IsConfigured() const;
    UInputAction* Action(FName Name) const;
};
