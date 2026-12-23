#pragma once
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Movement/SphericalCharacterMovementComponent.h"
#include "experiment/Goblin/GoblinRules.h"

// Authored layout uses tangent-plane metres. Combat uses world centimetres.
// Recast and the world route follower own their own chart conversions.
struct FGoblinDataMapper : FSphericalDataMapper
{
    static FVector SpawnNormal(const experiment::SphericalFrame& Frame,FVector2D MetersOnCap)
    {
        return (ToVector(Frame.up)*Frame.radiusMeters+ToVector(Frame.east)*MetersOnCap.X+
            ToVector(Frame.north)*MetersOnCap.Y).GetSafeNormal();
    }

    static experiment::EncounterObservation Observe(const experiment::SphericalFrame& Frame,FVector EventCenter,
        FVector Player,double LeaveMeters,bool ChildAlive,bool PlayerAlive,uint64 Directed)
    {
        return {Frame,Meters(EventCenter),Meters(Player),LeaveMeters,ChildAlive,PlayerAlive,Directed};
    }

    static experiment::GoblinRouteKey Receipt(const FSphericalMotionKey& Key,const FSphericalRoute& Route)
    {
        return {Key.Run,Key.RecoveryGeneration,Key.Entity,Key.BindingRevision,Route.GoalRevision,Route.Serial,
            Route.NavRevision,Route.Binding.Epoch};
    }
};
