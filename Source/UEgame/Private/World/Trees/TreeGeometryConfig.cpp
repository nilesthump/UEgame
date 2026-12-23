#include "World/Trees/TreeGeometryConfig.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UTreeGeometryConfig::UTreeGeometryConfig()
{
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Wood(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Material=Wood.Object;
    TrunkSitesMeters={{6,-3},{10,-6},{13,7.8},{16,-8},{20,-10},{24,8},{23,-4},{27,3},
        {28,4},{29,10},{29,-9},{33,-15},{34,4},{36,15},{40,-3},{41,8}};
}

bool UTreeGeometryConfig::ValidateConfig() const
{
    for (const auto Site:TrunkSitesMeters) if (Site.ContainsNaN()) return false;
    return IsValid(Material) && Revision>0 && Sides>=6 && Sides<=32 &&
        RadiusCm>=4 && RadiusCm<=100 && HeightCm>=RadiusCm*3 && HeightCm<=2000 &&
        CutLimitCm>0 && CutLimitCm<RadiusCm*2 &&
        MinimumBridgeCm2>0 && MinimumBridgeCm2<RadiusCm*RadiusCm &&
        CollisionToleranceCm>0 && CollisionToleranceCm<.25 &&
        FallDegreesPerSecond>0 && FallDegreesPerSecond<=180 &&
        DropCmPerSecond>0 && DropCmPerSecond<=1000 &&
        SeparationCm>0 && SeparationCm<=200 && SeparationCmPerSecond>0 &&
        SeparationCmPerSecond<=500 && RecheckSeconds>0 && RecheckSeconds<=1;
}
