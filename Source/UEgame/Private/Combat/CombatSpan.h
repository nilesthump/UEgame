#pragma once
#include "Combat/CombatWorldBindings.h"

class AExperimentProjectile;
struct FCombatSpan
{
    double Begin{}, End{}, Seconds{};
    bool SampleBodies(TConstArrayView<FCombatMember> Members,TArray<FCombatSupportSample>& Out) const;
    FCombatSegment Body(const FCombatMember& M,double T) const
    {
        return M.Previous.Lerp(M.Current,FMath::Lerp(Begin,End,T));
    }
    FVector Center(const FCombatMember& M,double T) const
    {
        const auto S=Body(M,T);
        return (S.A+S.B)*.5;
    }
    double Travel(const FCombatMember& M) const
    {
        return M.Previous.TravelBound(M.Current)*(End-Begin);
    }
};

struct FCombatEvent
{
    double T{};
    int32 Attacker{}, Target{};
    bool bBlade{};
    AExperimentProjectile* Projectile{};
    experiment::ProjectileContact Impact;
};
