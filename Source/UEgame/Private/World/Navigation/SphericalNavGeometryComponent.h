#pragma once
#include "Components/PrimitiveComponent.h"
#include "experiment/Navigation/NavChartMath.h"
#include "SphericalNavGeometryComponent.generated.h"

// World collision stays with the source. These vertices are already in the
// navigation coordinate system and remain immutable while Recast gathers them.
struct FSphericalNavGeometry
{
    TArray<FVector> Vertices;
    TArray<int32> Indices;
    FBox Bounds{ForceInit};
    static TSharedPtr<const FSphericalNavGeometry> FromCollision(
        const UPrimitiveComponent& Source, const experiment::NavChartDomain& Chart, double MaxErrorCm);
    static TSharedPtr<const FSphericalNavGeometry> FromTriangles(
        TConstArrayView<FVector> WorldVertices, TConstArrayView<int32> SourceIndices,
        const experiment::NavChartDomain& Chart, double MaxErrorCm);
};

UCLASS()
class USphericalNavGeometryComponent final : public UPrimitiveComponent
{
    GENERATED_BODY()
public:
    USphericalNavGeometryComponent();
    bool SetSnapshot(TSharedPtr<const FSphericalNavGeometry> Frozen);
    FBox GetNavigationBounds() const override;
    bool IsNavigationRelevant() const override;
    bool DoCustomNavigableGeometryExport(FNavigableGeometryExport& Export) const override;
    FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
    FPrimitiveSceneProxy* CreateSceneProxy() override { return nullptr; }
private:
    TSharedPtr<const FSphericalNavGeometry> Snapshot;
};
