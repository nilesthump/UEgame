#pragma once
#include "Components/DynamicMeshComponent.h"
#include "World/Trees/TreeWorldTypes.h"
#include "TreeGeometryComponent.generated.h"

class UTreeGeometryConfig;
struct FSphericalObstacleUpdate;

struct FTreeGeometrySnapshot
{
    TArray<FTreeRegionSample> Hulls;
    uint64 Revision{};
};

UCLASS()
class UTreeGeometryComponent final : public UDynamicMeshComponent
{
    GENERATED_BODY()
public:
    UTreeGeometryComponent();
    bool StageGeometry(const FTreeMaterialState& State,const UTreeGeometryConfig& Config);
    bool ValidateStagedBody(bool bActive) const;
    bool ActivatePreparedGeometry(bool bActive);
    bool ExportObstacle(const experiment::material::GeometryKey& Key,FSphericalObstacleUpdate& Out) const;
    const FTreeGeometrySnapshot& CollisionSnapshot() const { return Cooked; }
    const TArray<FTreeRegionSample>& CaptureRegions() const { return Regions; }
private:
    FTreeGeometrySnapshot Cooked;
    TArray<FTreeRegionSample> Regions;
};
