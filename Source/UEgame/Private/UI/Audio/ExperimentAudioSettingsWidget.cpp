#include "UI/Audio/ExperimentAudioSettingsWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "InputCoreTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

UExperimentSubsystem* UExperimentAudioSettingsWidget::GetSettingsOwner() const
{
    auto* Instance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    return Instance ? Instance->GetSubsystem<UExperimentSubsystem>() : nullptr;
}

float UExperimentAudioSettingsWidget::ReadLevel(FChannel Channel) const
{
    const auto* Owner = GetSettingsOwner();
    return Owner ? Owner->GetAudioSettings().*Channel : 0.f;
}

FText UExperimentAudioSettingsWidget::LevelText(FChannel Channel) const
{
    return FText::AsPercent(ReadLevel(Channel));
}

void UExperimentAudioSettingsWidget::ChangeLevel(float Value, FChannel Channel)
{
    if (auto* Owner = GetSettingsOwner())
    {
        FLocalAudioSettings Intent = Owner->GetAudioSettings();
        Intent.*Channel = Value;
        Owner->ApplyAudioSettingsIntent(GetOwningLocalPlayer(), Intent);
    }
}

FReply UExperimentAudioSettingsWidget::Close()
{
    OnCloseRequested.Broadcast();
    return FReply::Handled();
}

FReply UExperimentAudioSettingsWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    const FKey Key = Event.GetKey();
    if (Key == EKeys::Escape || Key == EKeys::F10 || Key == EKeys::Gamepad_FaceButton_Right)
        return Event.IsRepeat() ? FReply::Handled() : Close();
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FReply UExperimentAudioSettingsWidget::NativeOnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event)
{
    if (auto Slider = FirstSlider.Pin())
        return FReply::Handled().SetUserFocus(Slider.ToSharedRef(), Event.GetCause());
    return Super::NativeOnFocusReceived(Geometry, Event);
}

TSharedRef<SWidget> UExperimentAudioSettingsWidget::RebuildWidget()
{
    SetIsFocusable(true);
    const auto Rows = SNew(SVerticalBox);
    Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
        [SNew(STextBlock).Text(NSLOCTEXT("ExperimentAudio", "Settings", "声音设置"))];
    auto AddChannel = [this, &Rows](const FText& Label, FChannel Channel)
    {
        const auto Slider = SNew(SSlider).IsFocusable(true).RequiresControllerLock(false).StepSize(0.05f)
            .Value_UObject(this, &UExperimentAudioSettingsWidget::ReadLevel, Channel)
            .OnValueChanged_UObject(this, &UExperimentAudioSettingsWidget::ChangeLevel, Channel);
        if (Channel == &FLocalAudioSettings::Master) FirstSlider = Slider;
        Rows->AddSlot().AutoHeight().Padding(0, 6)
            [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [SNew(SBox).WidthOverride(78)[SNew(STextBlock).Text(Label)]]
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                [Slider]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
                [SNew(SBox).WidthOverride(52)[SNew(STextBlock).Justification(ETextJustify::Right)
                    .Text_UObject(this, &UExperimentAudioSettingsWidget::LevelText, Channel)]]];
    };
    AddChannel(NSLOCTEXT("ExperimentAudio", "Master", "总音量"), &FLocalAudioSettings::Master);
    AddChannel(NSLOCTEXT("ExperimentAudio", "Effects", "音效"), &FLocalAudioSettings::Effects);
    AddChannel(NSLOCTEXT("ExperimentAudio", "Environment", "环境"), &FLocalAudioSettings::Environment);
    AddChannel(NSLOCTEXT("ExperimentAudio", "Voice", "语音"), &FLocalAudioSettings::Voice);
    Rows->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 12, 0, 0)
        [SNew(SButton).Text(NSLOCTEXT("ExperimentAudio", "Close", "关闭"))
            .OnClicked_UObject(this, &UExperimentAudioSettingsWidget::Close)];
    return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBorder).Padding(20)[SNew(SBox).WidthOverride(340)[Rows]]];
}
