#pragma once
#include "Engine/DataAsset.h"
#include "ExperimentCheckpointConfig.generated.h"

UCLASS()
class UExperimentCheckpointConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, Category="Checkpoint", meta=(ClampMin="0.001"))
    double IntervalSeconds = 30.0;
    UPROPERTY(EditDefaultsOnly, Category="Checkpoint")
    int32 MaxBundleBytes = 256*1024*1024;
    UPROPERTY(EditDefaultsOnly, Category="Checkpoint")
    int32 MaxEntities = 65536;
    UPROPERTY(EditDefaultsOnly, Category="Checkpoint")
    int32 MaxDiagnostics = 128;
    bool ValidateConfig() const
    {
        return FMath::IsFinite(IntervalSeconds) && IntervalSeconds > 0 && MaxBundleBytes > 0 &&
            MaxBundleBytes <= 256*1024*1024 && MaxEntities > 0 && MaxEntities <= 65536 &&
            MaxDiagnostics > 0 && MaxDiagnostics <= 128;
    }
};
