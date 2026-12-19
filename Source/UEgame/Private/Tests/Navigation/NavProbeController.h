#pragma once
#include "AIController.h"
#include "NavProbeController.generated.h"

UCLASS(Transient,NotBlueprintable)
class ANavProbeController final : public AAIController
{
    GENERATED_BODY()
public:
    explicit ANavProbeController(const FObjectInitializer& Initializer);
};
