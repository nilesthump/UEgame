#pragma once
#include "Engine/DataAsset.h"
#include "experiment/Environment/EnvironmentRules.h"
#include "EnvironmentConfig.generated.h"

class UNiagaraSystem;
class UMaterialInterface;
class UStaticMesh;

UCLASS()
class UEnvironmentConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    UEnvironmentConfig();
    experiment::EnvironmentPolicy Policy() const;
    bool ValidateConfig() const;
    UPROPERTY(EditDefaultsOnly) int64 Revision=1;
    UPROPERTY(EditDefaultsOnly) double DrySeconds=30.;
    UPROPERTY(EditDefaultsOnly) double RainDecay=.006;
    UPROPERTY(EditDefaultsOnly) double GrowthPerSecond=.5;
    UPROPERTY(EditDefaultsOnly) double IgnitionStrength=.55;
    UPROPERTY(EditDefaultsOnly) double MaxStepSeconds=.05;
    UPROPERTY(EditDefaultsOnly) double WoodKgPerM3=460.;
    UPROPERTY(EditDefaultsOnly) double WoodBurnSeconds=230.;
    UPROPERTY(EditDefaultsOnly) double GrassKg=.35;
    UPROPERTY(EditDefaultsOnly) double GrassBurnSeconds=12.;
    UPROPERTY(EditDefaultsOnly) double FlameReachCm=65.;
    UPROPERTY(EditDefaultsOnly) double ContactToleranceCm=.01;
    UPROPERTY(EditDefaultsOnly) double GrassWidthCm=75.;
    UPROPERTY(EditDefaultsOnly) double GrassHeightCm=12.;
    UPROPERTY(EditDefaultsOnly) double DamageCellCm=100.;
    UPROPERTY(EditDefaultsOnly) double MaxThinning=.32;
    UPROPERTY(EditDefaultsOnly) double BurnStep=.025;
    UPROPERTY(EditDefaultsOnly) int32 StepsPerPump=64;
    UPROPERTY(EditDefaultsOnly) TArray<FVector2D> GrassSitesMeters;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> PatchMesh;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> FlameMesh;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UMaterialInterface> Surface;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UNiagaraSystem> Fire;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UNiagaraSystem> Rain;
};
