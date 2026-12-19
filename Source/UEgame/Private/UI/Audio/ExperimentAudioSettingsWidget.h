#pragma once
#include "Audio/LocalAudioSettings.h"
#include "Blueprint/UserWidget.h"
#include "ExperimentAudioSettingsWidget.generated.h"

class SSlider;
class UExperimentSubsystem;

UCLASS()
class UExperimentAudioSettingsWidget final : public UUserWidget
{
    GENERATED_BODY()
public:
    FSimpleMulticastDelegate OnCloseRequested;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual FReply NativeOnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
    using FChannel = float FLocalAudioSettings::*;
    UExperimentSubsystem* GetSettingsOwner() const;
    float ReadLevel(FChannel Channel) const;
    FText LevelText(FChannel Channel) const;
    void ChangeLevel(float Value, FChannel Channel);
    FReply Close();
    TWeakPtr<SSlider> FirstSlider;
};
