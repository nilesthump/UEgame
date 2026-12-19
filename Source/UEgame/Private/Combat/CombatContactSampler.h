#pragma once
#include "CoreMinimal.h"

class UCapsuleComponent;
enum class ECombatAttackPhase : uint8 { Idle, Windup, Active, Recovery };
struct FCombatSegment
{
    FVector A{}, B{};
    double Radius{};
    FCombatSegment Lerp(const FCombatSegment& To,double T) const;
    static FCombatSegment Body(const UCapsuleComponent& Capsule);
    double TravelBound(const FCombatSegment& To) const;
};

struct FCombatContactSampler
{
    using FSample = TFunctionRef<FCombatSegment(double)>;
    static double Separation(const FCombatSegment& A,const FCombatSegment& B);
    // Both callbacks evaluate the same instant on a common interval. Bounds
    // must include rotation arc length, not merely endpoint displacement.
    static TOptional<double> RefineFirstContact(FSample A,FSample B,double TravelBoundCm,double ToleranceCm);
    static bool InExplosion(const FCombatSegment& Body,FVector Center,double Radius);
};
