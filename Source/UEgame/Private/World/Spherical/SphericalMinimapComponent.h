#pragma once
#include "Components/ActorComponent.h"
#include "SphericalMinimapComponent.generated.h"

class ASphericalWorldRoot;
class ASphericalMinimapRig;
class UExperimentSubsystem;
class USphericalMinimapWidget;
class UTextureRenderTarget2D;

UCLASS()
class USphericalMinimapComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    USphericalMinimapComponent();
    void BindSpatial(ASphericalWorldRoot* InRoot,UExperimentSubsystem* InHost);
    void SetMapVisible(bool bVisible);
    void RefreshBinding();
    void RefreshChangedControls();
    void RotateMap(FVector2D Delta);
    void ZoomMap(float Steps);
    uint64 GetBindingGeneration() const { return Generation; }
    UTextureRenderTarget2D* GetDisplayedTarget() const;
    virtual void TickComponent(float DeltaTime,ELevelTick Type,FActorComponentTickFunction* Tick) override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void RefreshDisplay(bool bPassive);
    uint64 LastCaptureFrame = MAX_uint64;
    void Invalidate();
    void ReleaseDisplay();
    void OnPawnChanged(APawn* NewPawn);
    FDelegateHandle PawnChangedHandle;
    TWeakObjectPtr<ASphericalWorldRoot> Root;
    TWeakObjectPtr<UExperimentSubsystem> Host;
    TWeakObjectPtr<APawn> Pawn;
    TWeakObjectPtr<ASphericalMinimapRig> Rig;
    UPROPERTY() TObjectPtr<USphericalMinimapWidget> Widget;
    uint64 Generation = 0, Run = 0, Recovery = 0, Revision = 0;
    FQuat Orientation = FQuat::Identity;
    float Distance = 165.f;
    FVector PreviousNormal = FVector::ZeroVector, PreviousHeading = FVector::ZeroVector;
    bool bRequested = true, bDirty = true;
};
