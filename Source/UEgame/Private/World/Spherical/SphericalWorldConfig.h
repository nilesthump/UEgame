#pragma once
#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "SphericalWorldConfig.generated.h"

UCLASS()
class USphericalWorldConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    USphericalWorldConfig();
    UPROPERTY(EditDefaultsOnly) int64 SpatialRevision = 1;
    UPROPERTY(EditDefaultsOnly) FVector CenterLocalMeters = FVector(0,0,-180);
    UPROPERTY(EditDefaultsOnly) double RadiusMeters = 180.0;
    UPROPERTY(EditDefaultsOnly) FVector EastLocal = FVector::ForwardVector;
    UPROPERTY(EditDefaultsOnly) FVector NorthLocal = FVector::RightVector;
    UPROPERTY(EditDefaultsOnly) FVector UpLocal = FVector::UpVector;
    UPROPERTY(EditDefaultsOnly) FVector NorthAxisLocal = FVector(0,0.8,0.6);
    UPROPERTY(EditDefaultsOnly) FVector PrimeMeridianLocal = FVector(0,-0.6,0.8);

    // Source dimensions of the authored triangular surface, before uniform scaling.
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> LocalSurfaceMesh;
    UPROPERTY(EditDefaultsOnly) double MeshRadiusMeters = 180.0;
    UPROPERTY(EditDefaultsOnly) FVector2D MeshHalfSizeMeters = FVector2D(60,40);
    UPROPERTY(EditDefaultsOnly) double WallThicknessMeters = 1.0;
    UPROPERTY(EditDefaultsOnly) double WallHeightMeters = 16.0;

    // Coordinates are tangent-plane metre offsets from the active cap center.
    UPROPERTY(EditDefaultsOnly) FVector2D TownGate = FVector2D(-24,0);
    UPROPERTY(EditDefaultsOnly) FVector2D RoadMarker = FVector2D(9,0);
    UPROPERTY(EditDefaultsOnly) TArray<FVector2D> TownOutline;
    UPROPERTY(EditDefaultsOnly) TArray<FVector2D> ForestOutline;
    UPROPERTY(EditDefaultsOnly) FLinearColor TownMapColor = FLinearColor(0.9f,0.32f,0.065f);
    UPROPERTY(EditDefaultsOnly) FLinearColor ForestMapColor = FLinearColor(0.08f,0.75f,0.24f);
};
