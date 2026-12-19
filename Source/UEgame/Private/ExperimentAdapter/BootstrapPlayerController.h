#pragma once
#include "World/Player/ExperimentPlayerController.h"
#include "BootstrapPlayerController.generated.h"

class USphericalMinimapComponent;
class UExperimentAudioSettingsWidget;

UCLASS()
class ABootstrapPlayerController final : public AExperimentPlayerController
{
    GENERATED_BODY()
public:
    ABootstrapPlayerController();
    USphericalMinimapComponent* GetMinimap() const { return Minimap; }
    void SetRecoveryMenuActive(bool bActive);
    void SetRecoveryControlsBlocked(bool bBlocked);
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
    bool bRecoveryControlsBlocked = false;
};
