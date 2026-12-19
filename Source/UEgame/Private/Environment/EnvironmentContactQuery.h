#pragma once
#include "Environment/EnvironmentTypes.h"
class UEnvironmentConfig;

struct FEnvironmentContactQuery
{
    FVector CenterCm;
    const UEnvironmentConfig& Config;
    bool CaptureFireballTargets(const FEnvironmentRuntime& State,const std::vector<FEnvironmentPath>& Paths,
        TConstArrayView<FCombatIgnition> Impacts,std::vector<experiment::EnvironmentIgnition>& Hits) const;
    TOptional<double> FindEarliestFlameContacts(const FEnvironmentRuntime& State,
        const std::vector<FEnvironmentPath>& Paths,double Seconds) const;
    bool Spread(FEnvironmentRuntime& State,const std::vector<FEnvironmentPath>& Paths,double Alpha) const;
    std::optional<std::vector<experiment::FlameVolume>> Flames(const FEnvironmentPath& Path,
        double Alpha,double Intensity) const;
};
