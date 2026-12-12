#pragma once
#include "Engine/DataAsset.h"
#include "SphericalNavigationConfig.generated.h"

UCLASS()
class USphericalNavigationConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly) int64 Revision = 1;
    UPROPERTY(EditDefaultsOnly) double MinimumUpCosine = 0.90;
    UPROPERTY(EditDefaultsOnly) double MinimumHeightMeters = -25;
    UPROPERTY(EditDefaultsOnly) double MaximumHeightMeters = 30;
    UPROPERTY(EditDefaultsOnly) double MaximumChartErrorCm = 2;
    UPROPERTY(EditDefaultsOnly) double AgentRadiusCm = 34;
    UPROPERTY(EditDefaultsOnly) double AgentHalfHeightCm = 88;
    UPROPERTY(EditDefaultsOnly) double MinimumWalkableFloorZ = 0.71;
    UPROPERTY(EditDefaultsOnly) double MaximumStepCm = 45;
    UPROPERTY(EditDefaultsOnly) double MaximumWorldSegmentCm = 110;
};
