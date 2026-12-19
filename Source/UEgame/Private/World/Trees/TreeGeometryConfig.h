#pragma once
#include "Engine/DataAsset.h"
#include "TreeGeometryConfig.generated.h"

class UMaterialInterface;

UCLASS()
class UTreeGeometryConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    UTreeGeometryConfig();
    bool ValidateConfig() const;
    UPROPERTY(EditDefaultsOnly) int64 Revision=1;
    UPROPERTY(EditDefaultsOnly) int32 Sides=12;
    UPROPERTY(EditDefaultsOnly) double RadiusCm=28;
    UPROPERTY(EditDefaultsOnly) double HeightCm=440;
    UPROPERTY(EditDefaultsOnly) double CutLimitCm=16;
    UPROPERTY(EditDefaultsOnly) double MinimumBridgeCm2=.04;
    UPROPERTY(EditDefaultsOnly) double CollisionToleranceCm=.04;
    UPROPERTY(EditDefaultsOnly) double FallDegreesPerSecond=90;
    UPROPERTY(EditDefaultsOnly) double DropCmPerSecond=150;
    UPROPERTY(EditDefaultsOnly) double SeparationCm=56;
    UPROPERTY(EditDefaultsOnly) double SeparationCmPerSecond=65;
    UPROPERTY(EditDefaultsOnly) double RecheckSeconds=.15;
    UPROPERTY(EditDefaultsOnly) TArray<FVector2D> TrunkSitesMeters;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UMaterialInterface> Material;
};
