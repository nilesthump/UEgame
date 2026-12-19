#pragma once
#include "World/Movement/SphericalCharacterMovementComponent.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "experiment/Combat/CombatRules.h"

struct FCombatDataMapper : FSphericalDataMapper
{
    static experiment::CombatEntityKey ToCore(FSphericalMotionKey Key)
    {
        return {Key.Run,Key.Entity,Key.BindingRevision};
    }
    static FVector ToUEPlan(const experiment::SphericalFrame& Frame,FVector Victim,FVector Source,
        double UpSpeed,double AwaySpeed)
    {
        const auto Up=(Victim-Centimeters(Frame.centerMeters)).GetSafeNormal();
        auto Away=FVector::VectorPlaneProject(Victim-Source,Up).GetSafeNormal();
        if (Away.IsNearlyZero()) Away=FVector::CrossProduct(ToVector(Frame.northAxis),Up).GetSafeNormal();
        return Up*UpSpeed+Away*AwaySpeed;
    }
};
