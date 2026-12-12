#pragma once

#include "GameFramework/Character.h"
#include "MovementProbeCharacter.generated.h"

UCLASS(Transient, NotBlueprintable)
class AMovementProbeCharacter final : public ACharacter
{
    GENERATED_BODY()
public:
    explicit AMovementProbeCharacter(const FObjectInitializer& Initializer);
};
