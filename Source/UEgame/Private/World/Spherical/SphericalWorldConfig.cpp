#include "World/Spherical/SphericalWorldConfig.h"

USphericalWorldConfig::USphericalWorldConfig()
{
    TownOutline = {FVector2D(-49,-17), FVector2D(-31,-19), FVector2D(-21,-6),
                   FVector2D(-26,13), FVector2D(-47,16)};
    ForestOutline = {FVector2D(16,-19), FVector2D(39,-27), FVector2D(53,-9),
                     FVector2D(46,25), FVector2D(21,22), FVector2D(13,7)};
}
