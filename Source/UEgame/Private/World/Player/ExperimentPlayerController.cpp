#include "World/Player/ExperimentPlayerController.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/PlayerDataMapper.h"
#include "World/Player/ViewSwitchTrace.h"
#include "World/Player/CombatInputTrace.h"
#include "World/Player/PlayerAxisTrace.h"
#include "World/Spherical/SphericalMinimapComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"
#include "UI/Player/PlayerAimWidget.h"

#if WITH_DEV_AUTOMATION_TESTS
FViewSwitchTrace::FObserver& FViewSwitchTrace::Observed()
{
    static FObserver Observer;
    return Observer;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
FPlayerAxisTrace::FObserver& FPlayerAxisTrace::Observed()
{
    static FObserver Observer;
    return Observer;
}
#endif

AExperimentPlayerController::AExperimentPlayerController()
{
    PlayerCameraManagerClass = AExperimentPlayerCameraManager::StaticClass();
    OverridePlayerInputClass = UEnhancedPlayerInput::StaticClass();
}
AExperimentCharacter* AExperimentPlayerController::Character() const { return Cast<AExperimentCharacter>(GetPawn()); }
AExperimentPlayerCameraManager* AExperimentPlayerController::PlayerCamera() const { return Cast<AExperimentPlayerCameraManager>(PlayerCameraManager); }
bool AExperimentPlayerController::IsPlayerControlReady() const
{
    const auto* C = Character();
    return IsLocalController() && C && C->GetController() == this && C->GetPlayerConfig() == Config && Config &&
        C->PlayerMovement()->GetMotionKey().Run && PlayerCamera() && GetViewTarget() == C &&
        InputHost.IsValid() && ActiveContext.IsValid() && InputHost->HasMappingContext(ActiveContext.Get()) &&
        BindingHandles.Num() > 0;
}
bool AExperimentPlayerController::CanAccept() const
{
    if (bExternalBlock || !IsPlayerControlReady() || !Character()->CanPlay()) return false;
    return Character()->GetCombatStatus().bAlive;
}
bool AExperimentPlayerController::CanAct() const
{
    return CanAccept() && !Character()->GetCombatStatus().bStaggered;
}
bool AExperimentPlayerController::HasGameplayControl() const
{
    return CanAct() && HasGameplayBindings();
}
bool AExperimentPlayerController::HasGameplayBindings() const
{
    return !bExternalBlock && IsPlayerControlReady() && !bInspecting && ActiveContext.Get() == Config->Gameplay.Get() &&
        !IsPaused() && !IsMoveInputIgnored() && !IsLookInputIgnored() && GetWorld()->GetGameViewport();
}
bool AExperimentPlayerController::IsAiming(EPlayerAttack Attack) const
{
    return !bInspecting && CanAct() && Aiming.Contains(Attack);
}

void AExperimentPlayerController::SetupInputComponent()
{
    if (!InputComponent)
    {
        InputComponent = NewObject<UEnhancedInputComponent>(this,TEXT("PlayerEnhancedInput"));
        InputComponent->RegisterComponent();
    }
    Super::SetupInputComponent();
    RefreshPlayerBindings();
}
void AExperimentPlayerController::RemoveBindings()
{
    if (auto* Input=Cast<UEnhancedInputComponent>(InputComponent))
        for (const auto Handle : BindingHandles) Input->RemoveBindingByHandle(Handle);
    BindingHandles.Reset();
    if (InputHost.IsValid())
        InputHost->ControlMappingsRebuiltDelegate.RemoveDynamic(this,&AExperimentPlayerController::OnPlayerMappingsRebuilt);
    if (InputHost.IsValid() && ActiveContext.IsValid()) InputHost->RemoveMappingContext(ActiveContext.Get());
    ActiveContext.Reset();
    InputHost.Reset();
    Config = nullptr;
}
void AExperimentPlayerController::RefreshPlayerBindings()
{
    auto* C = Character();
    auto* NewConfig = C ? C->GetPlayerConfig() : nullptr;
    auto* Host = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
    auto* Input = Cast<UEnhancedInputComponent>(InputComponent);
    if (Config != NewConfig || InputHost.Get() != Host || !Input)
    {
        InterruptPlayerInput(EPlayerInterruption::World);
        RemoveBindings();
    }
    if (!Input || !Host || !NewConfig || !NewConfig->IsConfigured()) return;
    Config = NewConfig;
    InputHost = Host;
    if (BindingHandles.IsEmpty()) {
        Host->ControlMappingsRebuiltDelegate.AddUniqueDynamic(this,&AExperimentPlayerController::OnPlayerMappingsRebuilt);
        for (const auto& Pair : Config->Actions)
        {
            const auto* Action = Pair.Value.Get();
            if (Action->ValueType == EInputActionValueType::Boolean)
                BindingHandles.Add(Input->BindAction(Action,ETriggerEvent::Triggered,this,&AExperimentPlayerController::Observe,Pair.Key).GetHandle());
            else {
                BindingHandles.Add(Input->BindAction(Action,ETriggerEvent::Triggered,this,&AExperimentPlayerController::Axis,Pair.Key).GetHandle());
                BindingHandles.Add(Input->BindAction(Action,ETriggerEvent::Completed,this,&AExperimentPlayerController::Axis,Pair.Key).GetHandle());
            }
        }
    }
    ChangeContext();
    if (auto* Cam = PlayerCamera()) Cam->ApplyView(*C,false);
}
void AExperimentPlayerController::OnPlayerMappingsRebuilt()
{
    // Rebuilding the same IMC can change which physical key owns a held gesture.
    InterruptPlayerInput(EPlayerInterruption::Focus);
}
void AExperimentPlayerController::ChangeContext()
{
    if (!InputHost.IsValid() || !Config) return;
    auto* Needed = bInspecting ? Config->MapInspect.Get() : Config->Gameplay.Get();
    if (ActiveContext.Get() == Needed && InputHost->HasMappingContext(Needed)) return;
    FModifyContextOptions Options;
    Options.bIgnoreAllPressedKeysUntilRelease = true;
    if (ActiveContext.IsValid()) InputHost->RemoveMappingContext(ActiveContext.Get(),Options);
    InputHost->AddMappingContext(Needed,10,Options);
    ActiveContext = Needed;
}
void AExperimentPlayerController::SetPawn(APawn* InPawn)
{
    if (GetPawn() != InPawn) {
        InterruptPlayerInput(EPlayerInterruption::World);
        RemoveBindings();
    }
    Super::SetPawn(InPawn);
    if (InPawn) RefreshPlayerBindings();
}
void AExperimentPlayerController::InterruptPlayerInput(EPlayerInterruption Reason)
{
    ++Epoch;
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    if (FPlayerAxisTrace::Observed().IsBound())
        FPlayerAxisTrace::Observed().Broadcast(*this,{FPlayerAxisTrace::EPoint::Interrupted,Epoch});
#endif
    AwaitRelease.Append(PhysicalDown);
    Sources.Reset();
    ObservedActions.Reset();
    Edges.Reset();
    Pending.Reset();
    Aiming.Reset();
    RefreshAimIndicator();
    Move = MoveStick = MapDragDelta = FVector2D::ZeroVector;
    RotationInput = FRotator::ZeroRotator;
    bAxisArmed = false;
    bLookArmed = false;
    bMapAxesArmed = false;
    bJogStick = false;
    if (auto* C=Character()) { C->ConsumeMovementInputVector(); C->StopJumping(); }
    if ((Reason == EPlayerInterruption::Phase || Reason == EPlayerInterruption::World) && bInspecting) {
        bInspecting = false;
        ChangeContext();
    }
}
void AExperimentPlayerController::SetPlayerInputBlocked(bool bBlocked)
{
    if (bBlocked != bExternalBlock) InterruptPlayerInput(EPlayerInterruption::Focus);
    bExternalBlock = bBlocked;
}
void AExperimentPlayerController::FlushPressedKeys()
{
    InterruptPlayerInput(EPlayerInterruption::Focus);
    Super::FlushPressedKeys();
}

bool AExperimentPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    const uint64 ReceivedCycles = Params.EventTimestamp ? Params.EventTimestamp : FPlatformTime::Cycles64();
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    if (FPlayerAxisTrace::Observed().IsBound() &&
        (Params.Event!=IE_Axis || Params.AmountDepressed!=0.f))
    {
        // Axis events are not FInputEdges. Never allocate from NextInput.
        static uint64 AxisInputId=uint64(1)<<62;
        FPlayerAxisTrace::Observed().Broadcast(*this,
            {FPlayerAxisTrace::EPoint::Raw,Epoch,0,{},&Params,++AxisInputId});
    }
#endif
    const bool bPress = Params.Event == IE_Pressed;
    if (!bPress && Params.Event != IE_Released) return Super::InputKey(Params);
    const bool HadPress = PhysicalDown.Contains(Params.Key);
    if (bPress) PhysicalDown.Add(Params.Key);
    else PhysicalDown.Remove(Params.Key);
    const bool Ignore = AwaitRelease.Contains(Params.Key);
    if (!bPress) AwaitRelease.Remove(Params.Key);
    if (!Ignore && bPress != HadPress && ActiveContext.IsValid() && Config && CanAccept())
    {
        for (const auto& M : ActiveContext->GetMappings())
        {
            if (M.Key != Params.Key || !M.Action || M.Action->ValueType != EInputActionValueType::Boolean) continue;
            const auto* Name = Config->Actions.FindKey(const_cast<UInputAction*>(M.Action.Get()));
            if (Name && (bInspecting || *Name==TEXT("Map") || *Name==TEXT("SwitchView") || CanAct()))
                Edges.Add({*Name,Params.Key,bPress,++NextInput,ReceivedCycles,Epoch});
            else if (bPress) AwaitRelease.Add(Params.Key);
        }
    }
    else if (bPress && !CanAccept()) AwaitRelease.Add(Params.Key);
    return Super::InputKey(Params);
}
void AExperimentPlayerController::Observe(const FInputActionValue&,FName Name)
{
    ObservedActions.Add(Name);
}
bool AExperimentPlayerController::WasMappedTap(const FInputEdge& InputEdge) const
{
    // Ordinary digital keys can finish the input batch at zero, with no Started callback.
    // Accept both edges only if Enhanced Input evaluated the key under a plain active mapping.
    const auto* Enhanced = Cast<UEnhancedPlayerInput>(PlayerInput);
    const auto* Action = Config->Action(InputEdge.Action);
    return Enhanced && Action && Action->Modifiers.IsEmpty() && Action->Triggers.IsEmpty() &&
        Enhanced->WasJustPressed(InputEdge.Key) && Enhanced->WasJustReleased(InputEdge.Key) &&
        InputHost->QueryKeysMappedToAction(Action).Contains(InputEdge.Key) &&
        ActiveContext->GetMappings().ContainsByPredicate([&](const auto& Mapping) {
            return Mapping.Action == Action && Mapping.Key == InputEdge.Key && !Mapping.bShouldBeIgnored &&
                Mapping.Modifiers.IsEmpty() && Mapping.Triggers.IsEmpty();
        });
}
void AExperimentPlayerController::Edge(const FInputEdge& E)
{
#if WITH_DEV_AUTOMATION_TESTS
    const auto Entered=FViewSwitchTrace::Observed().IsBound() ? FPlatformTime::Cycles64() : 0;
#endif
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    const auto CombatEntered=FCombatInputTrace::Observed().IsBound() ? FPlatformTime::Cycles64() : 0;
#endif
    if (E.Epoch != Epoch || !CanAccept()) return;
    auto& Held = Sources.FindOrAdd(E.Action);
    if (E.bPressed) {
        if (Held.IsEmpty() && !ObservedActions.Contains(E.Action) && !WasMappedTap(E)) return;
        const bool bFirst = Held.IsEmpty();
        Held.Add(E.Key);
        if (!bFirst) return;
    } else {
        if (!Held.Remove(E.Key) || !Held.IsEmpty()) return;
    }
    if (E.Action == TEXT("Map") && E.bPressed) {
        InterruptPlayerInput(EPlayerInterruption::Map);
        bInspecting = !bInspecting;
        ChangeContext();
        return;
    }
    if (bInspecting) return;
    if (E.Action == TEXT("SwitchView") && E.bPressed)
    {
        PlayerCamera()->ApplyView(*Character(),true);
#if WITH_DEV_AUTOMATION_TESTS
        if (Entered)
        {
            const auto Applied=FPlatformTime::Cycles64();
            const auto Key=Character()->PlayerMovement()->GetMotionKey();
            const FViewSwitchTrace Sample{{Key.Run,Key.RecoveryGeneration,E.Epoch,E.Order},
                E.Cycles,Entered,Applied,PlayerCamera()->GetViewRevision()};
            FViewSwitchTrace::Observed().Broadcast(*this,Sample);
        }
#endif
        return;
    }
    if (!CanAct()) return;
    if (E.Action == TEXT("Jump")) {
        if (E.bPressed) Character()->Jump();
        // A zero-hold jump is consumed by the next movement step, even for a tap.
        else if (Character()->JumpMaxHoldTime > 0.f) Character()->StopJumping();
        return;
    }
    if (E.Action == TEXT("Dodge") && E.bPressed) { Character()->RequestDodge(); return; }
    EPlayerAttack Attack;
    if (E.Action == TEXT("Fireball")) Attack = EPlayerAttack::Fireball;
    else if (E.Action == TEXT("Rock")) Attack = EPlayerAttack::Rock;
    else if (E.Action == TEXT("Horizontal")) Attack = EPlayerAttack::Horizontal;
    else if (E.Action == TEXT("Vertical")) Attack = EPlayerAttack::Vertical;
    else return;
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    const auto TraceCombat=[&]()
    {
        if (!CombatEntered) return;
        const auto Applied=FPlatformTime::Cycles64();
        const auto Motion=Character()->PlayerMovement()->GetMotionKey();
        const FCombatInputTrace Value{{Motion.Run,Motion.RecoveryGeneration,E.Epoch,E.Order},
            Attack,E.Key,E.bPressed,E.Cycles,CombatEntered,Applied,PlayerCamera()->GetViewRevision()};
        FCombatInputTrace::Observed().Broadcast(*this,Value);
    };
#endif
    if (Attack == EPlayerAttack::Fireball || Attack == EPlayerAttack::Rock) {
        if (E.bPressed) {
            Aiming.Add(Attack);
            RefreshAimIndicator();
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
            TraceCombat();
#endif
            return;
        }
        if (!Aiming.Remove(Attack)) return;
        RefreshAimIndicator();
    } else if (!E.bPressed) return;
    const auto Key = Character()->PlayerMovement()->GetMotionKey();
    Pending.Add({Attack,{Key.Run,Key.RecoveryGeneration,Epoch,E.Order},Key,E.Order,E.Cycles,PlayerCamera()->GetViewRevision(),GFrameCounter});
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    TraceCombat();
#endif
}

void AExperimentPlayerController::Axis(const FInputActionValue& Value,FName Name)
{
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    const uint64 Entered=FPlayerAxisTrace::Observed().IsBound() ? FPlatformTime::Cycles64() : 0;
    if (Entered && (Name==TEXT("MoveStick") || Name==TEXT("LookStick")))
    {
        const auto Stick=Value.Get<FVector2D>();
        if (!Stick.IsZero())
        {
            using Point=FPlayerAxisTrace::EPoint;
            const auto Source=Name==TEXT("MoveStick") ? Point::MoveStick : Point::LookStick;
            FPlayerAxisTrace::Observed().Broadcast(*this,{Source,Epoch,Entered,Stick});
        }
    }
#endif
    if (!Config || !CanAccept()) return;
    const float Dt = GetWorld()->GetDeltaSeconds();
    if (bInspecting)
    {
        if (!bMapAxesArmed) return;
        auto* Minimap = FindComponentByClass<USphericalMinimapComponent>();
        if (!Minimap) return;
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
        if (Entered)
        {
            using Point=FPlayerAxisTrace::EPoint;
            if (Name==TEXT("Zoom") && Value.Get<float>()!=0.f)
                FPlayerAxisTrace::Observed().Broadcast(*this,{Point::MapZoom,Epoch,Entered,{Value.Get<float>(),0.}});
            if (Name==TEXT("RotateMouse") && !Value.Get<FVector2D>().IsZero())
                FPlayerAxisTrace::Observed().Broadcast(*this,{Point::MapRotate,Epoch,Entered,Value.Get<FVector2D>()});
        }
#endif
        if (Name == TEXT("Zoom")) Minimap->ZoomMap(Value.Get<float>());
        if (Name == TEXT("RotateStick")) Minimap->RotateMap(Value.Get<FVector2D>()*(Dt*100.f));
        // Drag can be rebound. Resolve it after the current batch of press/release edges.
        if (Name == TEXT("RotateMouse")) MapDragDelta += Value.Get<FVector2D>();
        return;
    }
    if (Name == TEXT("Move") && CanAct())
    {
        Move = Value.Get<FVector2D>();
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
        if (Entered && !Move.IsNearlyZero())
            FPlayerAxisTrace::Observed().Broadcast(*this,{FPlayerAxisTrace::EPoint::MoveAxis,Epoch,Entered,Move});
#endif
    }
    if (Name == TEXT("MoveStick") && CanAct()) MoveStick = Value.Get<FVector2D>();
    if (bLookArmed && (Name == TEXT("LookMouse") || Name == TEXT("LookStick"))) {
        const auto V = Value.Get<FVector2D>()*(Name == TEXT("LookMouse") ? Config->MouseDegrees : Config->StickDegreesPerSecond*Dt);
        AddYawInput(V.X);
        AddPitchInput(V.Y);
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
        if (Entered && Name==TEXT("LookMouse") && !V.IsZero())
            FPlayerAxisTrace::Observed().Broadcast(*this,{FPlayerAxisTrace::EPoint::MouseLookApplied,Epoch,Entered,V});
#endif
    }
}
void AExperimentPlayerController::ApplyMove()
{
    if (!bAxisArmed) {
        const auto* Keys = Config->Action(TEXT("Move"));
        const bool bHeldKeyboardAxis = ActiveContext->GetMappings().ContainsByPredicate(
            [&](const auto& M) { return M.Action == Keys && AwaitRelease.Contains(M.Key); });
        bAxisArmed = !bHeldKeyboardAxis && Move.IsNearlyZero() && MoveStick.IsNearlyZero() &&
            FMath::Abs(GetInputAnalogKeyState(EKeys::Gamepad_LeftX)) < .15 &&
            FMath::Abs(GetInputAnalogKeyState(EKeys::Gamepad_LeftY)) < .15;
        return;
    }
    auto* C = Character();
    const auto Up = -C->PlayerMovement()->GetGravityDirection();
    LastHeading = FPlayerDataMapper::Tangent(GetControlRotation().Vector(),Up,LastHeading);
    const auto AxisValue = (Move + MoveStick).GetClampedToMaxSize(1.);
    if (AxisValue.IsNearlyZero()) return;
    const bool bKeyboard = !Move.IsNearlyZero();
    const double Stick = MoveStick.Size();
    if (Stick >= Config->JogEnter) bJogStick = true;
    if (Stick <= Config->WalkEnter) bJogStick = false;
    const auto IsHeld = [this](FName Name) { const auto* Keys=Sources.Find(Name); return Keys && !Keys->IsEmpty(); };
    const bool bWalk = IsHeld(TEXT("Walk"));
    const ESphericalGait Gait = bWalk ? ESphericalGait::Walk : IsHeld(TEXT("Run")) ? ESphericalGait::Run :
        (bKeyboard || bJogStick) ? ESphericalGait::Jog : ESphericalGait::Walk;
    C->PlayerMovement()->SetLocomotionGait(C->PlayerMovement()->GetMotionKey(),Gait);
    C->AddMovementInput(LastHeading,AxisValue.Y);
    C->AddMovementInput(FVector::CrossProduct(Up,LastHeading),AxisValue.X);
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    if (FPlayerAxisTrace::Observed().IsBound())
    {
        // A held stick can still contribute even without a fresh raw event.
        using Point=FPlayerAxisTrace::EPoint;
        if (!MoveStick.IsZero())
            FPlayerAxisTrace::Observed().Broadcast(*this,{Point::MoveStick,Epoch,0,MoveStick});
        FPlayerAxisTrace::Observed().Broadcast(*this,{Point::MoveApplied,Epoch,0,AxisValue});
    }
#endif
}
void AExperimentPlayerController::PostProcessInput(float DeltaTime,bool bGamePaused)
{
    Super::PostProcessInput(DeltaTime,bGamePaused);
    const bool bPlayable = CanAccept() && !bGamePaused;
    const bool bVoluntary = bPlayable && CanAct();
    if (bWasPlayable && !bPlayable) InterruptPlayerInput(EPlayerInterruption::Phase);
    else if (bPlayable && bWasVoluntary && !bVoluntary) InterruptPlayerInput(EPlayerInterruption::Stagger);
    bWasPlayable = bPlayable;
    bWasVoluntary = bVoluntary;
    if (bPlayable)
    {
        TArray<FInputEdge> Batch = MoveTemp(Edges);
        for (const auto& E : Batch) Edge(E);
        const bool bStickNeutral = FMath::Abs(GetInputAnalogKeyState(EKeys::Gamepad_RightX)) < .15 &&
            FMath::Abs(GetInputAnalogKeyState(EKeys::Gamepad_RightY)) < .15;
        if (bInspecting) {
            const auto* Drag = Sources.Find(TEXT("Drag"));
            if (auto* Minimap = FindComponentByClass<USphericalMinimapComponent>())
            {
                if (Drag && !Drag->IsEmpty() && !MapDragDelta.IsNearlyZero()) Minimap->RotateMap(MapDragDelta);
                Minimap->RefreshChangedControls();
            }
            bMapAxesArmed |= bStickNeutral && FMath::Abs(GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis)) < .05 &&
                FMath::Abs(GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis)) < .05;
        } else {
            bLookArmed |= bStickNeutral;
            // Observe neutral input during stagger without moving the character.
            if (bVoluntary || !bAxisArmed) ApplyMove();
        }
    }
    MapDragDelta = FVector2D::ZeroVector;
    Edges.Reset();
    ObservedActions.Reset();
}
void AExperimentPlayerController::UpdateCameraManager(float DeltaSeconds)
{
    const uint64 Before = PlayerCamera() ? PlayerCamera()->GetViewSerial() : 0;
    Super::UpdateCameraManager(DeltaSeconds);
    auto Batch = MoveTemp(Pending);
    if (Batch.IsEmpty() || !CanAct() || bInspecting || !PlayerCamera()->GetFinalAim().IsSet()) return;
    const auto Aim = PlayerCamera()->GetFinalAim().GetValue();
    if (Aim.ViewSerial <= Before || Aim.GameFrame != GFrameCounter) return;
    for (const auto& Item : Batch)
    {
        if (!CanAct() || Epoch != Item.Input.controlEpoch || Aim.Binding != Item.Binding ||
            Item.ViewRevision != Aim.ViewRevision || Item.Frame != Aim.GameFrame || !Character()->ConsumeAttack.IsBound()) continue;
        Character()->ConsumeAttack.Execute({Item.Attack,Item.Input,Item.Order,Item.Cycles,Aim});
    }
}
void AExperimentPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
    InterruptPlayerInput(EPlayerInterruption::World);
    RemoveBindings();
    if (AimWidget) AimWidget->RemoveFromParent();
    AimWidget = nullptr;
    Super::EndPlay(Reason);
}

void AExperimentPlayerController::RefreshAimIndicator()
{
    if (!Aiming.IsEmpty() && !AimWidget && GetLocalPlayer()) {
        AimWidget = CreateWidget<UPlayerAimWidget>(this);
        if (!AimWidget || !AimWidget->AddToPlayerScreen(1)) { AimWidget = nullptr; return; }
    }
    if (AimWidget) AimWidget->SetVisibility(Aiming.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}
