#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Layout/Children.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Tests/AutomationCommon.h"
#include "UI/Audio/ExperimentAudioSettingsWidget.h"
#include "UI/Recovery/ExperimentRecoveryWidget.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Input/SSlider.h"
#include "World/Spherical/SphericalWorldRoot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalAudioSettingsChecks, "UEgame.WorldScenario.B11.AudioSettings",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
void FindSliders(const TSharedRef<SWidget>& Widget, TArray<TSharedPtr<SSlider>>& Output)
{
    if (Widget->GetType() == FName(TEXT("SSlider")))
    {
        Output.Add(StaticCastSharedRef<SSlider>(Widget));
        return;
    }
    auto* Children = Widget->GetChildren();
    for (int32 Index = 0; Index < Children->Num(); ++Index)
        FindSliders(Children->GetChildAt(Index), Output);
}

template<class PanelType = UExperimentAudioSettingsWidget>
PanelType* VisiblePanel(APlayerController* Player)
{
    for (TObjectIterator<PanelType> It; It; ++It)
        if (!It->IsTemplate() && It->IsInViewport() && It->GetOwningPlayer() == Player) return *It;
    return nullptr;
}

void PressControllerKey(APlayerController& Controller, FKey Key)
{
    for (auto Event : {IE_Pressed, IE_Released})
        Controller.InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Key,
            Event, FPlatformTime::Cycles64()));
}

void PressSlateKey(const FSlateUser& User, FKey Key)
{
    const FKeyEvent Event(Key, FModifierKeysState(), User.GetUserIndex(), false, 0, 0);
    FSlateApplication::Get().ProcessKeyDownEvent(Event);
    FSlateApplication::Get().ProcessKeyUpEvent(Event);
}

struct FRecoveryFocusCheck
{
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    uint64 Run{}, Generation{};
    double Deadline{}, ResumedSeconds{};
    uint64 ResumedRevision{};
    bool bCursorBeforeSettings{}, bSavedBeforeFault{}, bRequested{}, bResumed{};
};
}

bool FLocalAudioSettingsChecks::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    if (!TestNotNull(TEXT("Game world"), World)) return false;
    const TWeakObjectPtr<APlayerController> Controller = World->GetFirstPlayerController();
    if (!TestTrue(TEXT("Local controller with a Slate user"), Controller.IsValid() && Controller->IsLocalController() &&
            Controller->GetLocalPlayer() && Controller->GetLocalPlayer()->GetSlateUser().IsValid())) return false;

    auto Check = MakeShared<FRecoveryFocusCheck>();
    Check->bCursorBeforeSettings = Controller->bShowMouseCursor;
    for (TActorIterator<AExperimentWorldDirector> It(World); It; ++It) { Check->Director = *It; break; }
    if (!TestTrue(TEXT("Live world director"), Check->Director.IsValid())) return false;
    PressControllerKey(*Controller.Get(), EKeys::F10);
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller]()
    {
        if (!TestTrue(TEXT("Original controller remains active"), Controller.IsValid())) return true;
        auto* Player = Controller->GetLocalPlayer();
        auto* Panel = VisiblePanel(Controller.Get());
        if (!TestNotNull(TEXT("F10 opened local settings in the game viewport"), Panel)) return true;
        auto* Host = Controller->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        const auto Initial = Host->GetAudioSettings();
        ON_SCOPE_EXIT
        {
            auto Restore = Initial;
            Restore.Revision = Host->GetAudioSettings().Revision;
            Host->ApplyAudioSettingsIntent(Player, Restore);
        };
        const auto User = Player->GetSlateUser();
        auto Press = [&User](FKey Key) { PressSlateKey(*User, Key); };
        TArray<TSharedPtr<SSlider>> Sliders;
        FindSliders(Panel->TakeWidget(), Sliders);
        if (!TestEqual(TEXT("Four actual volume sliders"), Sliders.Num(), 4)) return true;
        const TArray<float FLocalAudioSettings::*> Channels = {&FLocalAudioSettings::Master,
            &FLocalAudioSettings::Effects, &FLocalAudioSettings::Environment, &FLocalAudioSettings::Voice};
        for (int32 Index = 0; Index < Sliders.Num(); ++Index)
        {
            if (Index) Press(Index % 2 ? EKeys::Gamepad_DPad_Down : EKeys::Down);
            TestTrue(TEXT("Navigation focuses each volume slider in order"), User->GetFocusedWidget() == Sliders[Index]);
            const auto Before = Host->GetAudioSettings();
            const bool Decrease = Before.*Channels[Index] >= 0.5f;
            const auto Key = Index % 2 ? (Decrease ? EKeys::Gamepad_DPad_Left : EKeys::Gamepad_DPad_Right)
                : (Decrease ? EKeys::Left : EKeys::Right);
            Press(Key);
            const auto After = Host->GetAudioSettings();
            for (int32 Other = 0; Other < Channels.Num(); ++Other)
            {
                const float Expected = Before.*Channels[Other] + (Other == Index ? (Decrease ? -0.05f : 0.05f) : 0.f);
                TestTrue(TEXT("Only the focused local setting moves by one step"),
                    FMath::IsNearlyEqual(After.*Channels[Other], Expected));
            }
            TestEqual(TEXT("One accepted settings revision per adjustment"), After.Revision, Before.Revision + 1);
        }
        const auto Current = Host->GetAudioSettings();
        TestFalse(TEXT("Old settings revision rejected"), Host->ApplyAudioSettingsIntent(Player, Initial));
        TestFalse(TEXT("An unidentified player cannot set levels"), Host->ApplyAudioSettingsIntent(nullptr, Current));
        TestEqual(TEXT("Rejected updates leave the revision unchanged"), Host->GetAudioSettings().Revision, Current.Revision);
        Press(EKeys::Gamepad_FaceButton_Right);
        TestNull(TEXT("Back closes the settings panel"), VisiblePanel(Controller.Get()));
        PressControllerKey(*Controller.Get(), EKeys::Gamepad_Special_Right);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller]()
    {
        if (!TestTrue(TEXT("The local controller remains active"), Controller.IsValid())) return true;
        if (TestNotNull(TEXT("The virtual controller opens settings again"), VisiblePanel(Controller.Get())))
            PressSlateKey(*Controller->GetLocalPlayer()->GetSlateUser(), EKeys::Escape);
        TestNull(TEXT("Escape returns to the running game"), VisiblePanel(Controller.Get()));
        PressControllerKey(*Controller.Get(), EKeys::F10);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Check]()
    {
        if (!Controller.IsValid() || !Check->Director.IsValid()) { AddError(TEXT("Local player or world unloaded")); return true; }
        if (!TestNotNull(TEXT("Settings are open before the checkpoint fault"), VisiblePanel(Controller.Get()))) return true;
        auto* Host = Controller->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* Recovery = Host->GetRecoveryCoordinator();
        const auto View = Host->View();
        auto* Root = Check->Director->GetSpatialRoot();
        auto* Surface = Root ? Root->FindComponentByClass<UStaticMeshComponent>() : nullptr;
        if (!TestTrue(TEXT("A persistent playable world owns the terrain"), Recovery && View && Surface)) return true;
        if (!Check->Deadline) Check->Deadline = FPlatformTime::Seconds() + 10;
        if (!Recovery->AllowsGameplay() && FPlatformTime::Seconds() < Check->Deadline) return false;
        if (!TestTrue(TEXT("Live coordinator accepts a checkpoint"), Recovery->RequestCheckpoint())) return true;
        if (!Check->bSavedBeforeFault)
        {
            Check->bSavedBeforeFault = true;
            return false;
        }
        Check->Run = View->runId;
        Check->Generation = View->recoveryGeneration;
        const auto PriorResponse = Surface->GetCollisionResponseToChannel(ECC_Pawn);
        Surface->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
        Host->PumpCheckpoint(Check->Director.Get());
        Surface->SetCollisionResponseToChannel(ECC_Pawn, PriorResponse);
        Check->bRequested = TestTrue(TEXT("The real failed terrain proof raises the recovery menu"),
            Recovery->GetState() == EExperimentRecoveryState::RecoveryPaused);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Check]()
    {
        if (!Check->bRequested || !Controller.IsValid()) return true;
        TestNull(TEXT("Recovery took control and removed settings"), VisiblePanel(Controller.Get()));
        auto* Menu = VisiblePanel<UExperimentRecoveryWidget>(Controller.Get());
        const auto Focus = Controller->GetLocalPlayer()->GetSlateUser()->GetFocusedWidget();
        TestTrue(TEXT("The recovery action receives keyboard focus"), Menu && Menu->HasUserFocusedDescendants(Controller.Get()) &&
            Focus && Focus->GetType() == FName(TEXT("SButton")));
        PressControllerKey(*Controller.Get(), EKeys::F10);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Check]()
    {
        if (!Check->bRequested || !Controller.IsValid()) return true;
        TestNull(TEXT("F10 cannot reopen settings over recovery"), VisiblePanel(Controller.Get()));
        PressSlateKey(*Controller->GetLocalPlayer()->GetSlateUser(), EKeys::Enter);
        Check->Deadline = FPlatformTime::Seconds() + 12;
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Check]()
    {
        if (!Check->bRequested || !Controller.IsValid() || !Check->Director.IsValid()) return true;
        auto* Host = Controller->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        const auto View = Host->View();
        const bool Resumed = View && View->runId == Check->Run && View->recoveryGeneration == Check->Generation + 1 &&
            Host->AllowsGameplay() && !Controller->IsMoveInputIgnored() && !Controller->IsLookInputIgnored();
        if (!Resumed && FPlatformTime::Seconds() < Check->Deadline) return false;
        if (!TestTrue(TEXT("Enter restores the saved run and enables normal player controls"), Resumed)) return true;
        const auto& Scene = Check->Director->GetEnvironment()->ReadEnvironment();
        if (!TestTrue(TEXT("Recovery returns to the current live rescue environment"),
            Scene.Mode==EEnvironmentMode::Live && Scene.Lease.Run==Check->Run && Scene.Lease.Epoch==1 &&
            Scene.Lease.Recovery==View->recoveryGeneration)) return true;
        Check->bResumed = true;
        Check->ResumedSeconds = Scene.Clock.seconds;
        Check->ResumedRevision = Scene.Revision;
        TestTrue(TEXT("Recovery restores the original cursor state"), !!Controller->bShowMouseCursor == Check->bCursorBeforeSettings);
        PressControllerKey(*Controller.Get(), EKeys::F10);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Check]()
    {
        if (!Check->bResumed || !Controller.IsValid() || !Check->Director.IsValid()) return true;
        // GetOldEraSeconds only advances in the B01 marker fixture.
        const auto& Scene = Check->Director->GetEnvironment()->ReadEnvironment();
        TestTrue(TEXT("The recovered rescue world keeps committing while settings are open"),
            Scene.Mode==EEnvironmentMode::Live && Scene.Lease.Run==Check->Run && Scene.Lease.Epoch==1 &&
            Scene.Lease.Recovery==Check->Generation+1 && Scene.Revision>Check->ResumedRevision &&
            Scene.Clock.seconds>Check->ResumedSeconds);
        if (TestNotNull(TEXT("F10 opens settings again after recovery"), VisiblePanel(Controller.Get())))
            PressSlateKey(*Controller->GetLocalPlayer()->GetSlateUser(), EKeys::Escape);
        TestNull(TEXT("Escape returns to the running game"), VisiblePanel(Controller.Get()));
        return true;
    }));
    return true;
}
#endif
