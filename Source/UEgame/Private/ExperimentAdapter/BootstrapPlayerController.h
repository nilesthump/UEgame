#pragma once
#include "GameFramework/PlayerController.h"
#include "BootstrapPlayerController.generated.h"

class USphericalMinimapComponent;
class UExperimentAudioSettingsWidget;

UCLASS()
class ABootstrapPlayerController final : public APlayerController
{
    GENERATED_BODY()
public:
    ABootstrapPlayerController();
    USphericalMinimapComponent* GetMinimap() const { return Minimap; }
    void SetRecoveryMenuActive(bool bActive);
protected:
    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY() TObjectPtr<USphericalMinimapComponent> Minimap;
    UPROPERTY(Transient) TObjectPtr<UExperimentAudioSettingsWidget> AudioPanel;
    void ToggleAudioSettings();
    void CloseAudioSettings();
    bool bCursorBeforeAudio = false;
    bool bRecoveryMenuActive = false;
};
