#pragma once
#include "GameFramework/PlayerController.h"
#include "BootstrapPlayerController.generated.h"

class USphericalMinimapComponent;

UCLASS()
class ABootstrapPlayerController final : public APlayerController
{
    GENERATED_BODY()
public:
    ABootstrapPlayerController();
    USphericalMinimapComponent* GetMinimap() const { return Minimap; }
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY() TObjectPtr<USphericalMinimapComponent> Minimap;
};
