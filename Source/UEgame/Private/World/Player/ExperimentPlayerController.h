#pragma once
#include "GameFramework/PlayerController.h"
#include "World/Player/PlayerCombatInput.h"
#include "ExperimentPlayerController.generated.h"

class AExperimentCharacter;
class AExperimentPlayerCameraManager;
class UExperimentPlayerConfig;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;
class UPlayerAimWidget;
struct FInputActionValue;
UCLASS()
class AExperimentPlayerController : public APlayerController
{
    GENERATED_BODY()
public:
    AExperimentPlayerController();
    void RefreshPlayerBindings();
    void SetPlayerInputBlocked(bool bBlocked);
    void InterruptPlayerInput(EPlayerInterruption Reason);
    bool IsPlayerControlReady() const;
    bool HasGameplayControl() const;
    bool HasGameplayBindings() const;
    bool IsMapInspecting() const { return bInspecting; }
    bool IsAiming(EPlayerAttack Attack) const;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void FlushPressedKeys() override;
    virtual void SetPawn(APawn* InPawn) override;
protected:
    virtual void SetupInputComponent() override;
    virtual void PostProcessInput(float DeltaTime, bool bGamePaused) override;
    virtual void UpdateCameraManager(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    struct FInputEdge
    {
        FName Action;
        FKey Key;
        bool bPressed{};
        uint64 Order{}, Cycles{}, Epoch{};
    };
    struct FPending
    {
        EPlayerAttack Attack{};
        experiment::diagnostics::InputKey Input;
        FSphericalMotionKey Binding;
        uint64 Order{}, Cycles{}, ViewRevision{}, Frame{};
    };
    UPROPERTY(Transient) TObjectPtr<UExperimentPlayerConfig> Config;
    UPROPERTY(Transient) TObjectPtr<UPlayerAimWidget> AimWidget;
    TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> InputHost;
    TWeakObjectPtr<UInputMappingContext> ActiveContext;
    TArray<uint32> BindingHandles;
    TArray<FInputEdge> Edges;
    TArray<FPending> Pending;
    TSet<FKey> PhysicalDown, AwaitRelease;
    TMap<FName,TSet<FKey>> Sources;
    TSet<FName> ObservedActions;
    TSet<EPlayerAttack> Aiming;
    uint64 Epoch{1}, NextInput{};
    bool bInspecting{}, bExternalBlock{}, bJogStick{}, bAxisArmed{true}, bLookArmed{true}, bMapAxesArmed{true}, bWasPlayable{};
    FVector LastHeading{FVector::ForwardVector};
    FVector2D Move{}, MoveStick{}, MapDragDelta{};
    bool CanAccept() const;
    bool CanAct() const;
    bool bWasVoluntary{};
    AExperimentCharacter* Character() const;
    AExperimentPlayerCameraManager* PlayerCamera() const;
    void ChangeContext();
    UFUNCTION() void OnPlayerMappingsRebuilt();
    void RemoveBindings();
    void Observe(const FInputActionValue& Value,FName Action);
    bool WasMappedTap(const FInputEdge& InputEdge) const;
    void Axis(const FInputActionValue& Value,FName Action);
    void Edge(const FInputEdge& Value);
    void ApplyMove();
    void RefreshAimIndicator();
};
