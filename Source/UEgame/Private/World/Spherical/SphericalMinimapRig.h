#pragma once
#include "GameFramework/Actor.h"
#include "SphericalMinimapRig.generated.h"

class UInstancedStaticMeshComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UMaterialInterface;

struct FSphericalMapFrame
{
    uint64 Run{}, Generation{};
    FVector Player{}, Heading{};
    FVector TownGate{}, RoadMarker{};
    TArray<FVector> Town, Forest;
};
UCLASS()
class ASphericalMinimapRig final : public AActor
{
    GENERATED_BODY()
public:
    ASphericalMinimapRig();
    void BeginBinding(uint64 RunId, uint64 BindingGeneration, FLinearColor TownColor, FLinearColor ForestColor);
    void ClearFrame();
    bool NeedsInitialRefresh() const;
    bool Draw(const FSphericalMapFrame& Frame, FQuat Orientation, float Distance);
    UTextureRenderTarget2D* GetRenderedTarget() const;
private:
    UPROPERTY() TObjectPtr<USceneComponent> GlobeRoot;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Capture;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Globe;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Town;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Forest;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Landmarks;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Player;
    UPROPERTY() TObjectPtr<UMaterialInterface> Material;
    uint64 Run{}, Generation{};
    uint64 FirstCaptureFrame{};
    bool bCaptured = false, bAwaitingMaterials = false;
};
