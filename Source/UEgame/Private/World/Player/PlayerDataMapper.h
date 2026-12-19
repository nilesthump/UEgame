#pragma once
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "experiment/Player/DodgeRules.h"

struct FPlayerDataMapper
{
    static experiment::DodgeParams DodgeParameters(const UExperimentPlayerConfig& Config)
    {
        return {{Config.QuickstepCm/100.,Config.QuickstepSeconds,Config.QuickstepProtection},
                {Config.RollCm/100.,Config.RollSeconds,Config.RollProtection},.001};
    }
    static FVector Tangent(FVector Forward,FVector Up,FVector Fallback)
    {
        FVector Direction = FVector::VectorPlaneProject(Forward,Up).GetSafeNormal();
        if (Direction.IsNearlyZero()) Direction = FVector::VectorPlaneProject(Fallback,Up).GetSafeNormal();
        if (Direction.IsNearlyZero()) {
            FVector Other;
            Up.FindBestAxisVectors(Direction,Other);
        }
        return Direction;
    }
};
