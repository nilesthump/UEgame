#pragma once
#include "World/Trees/TreeWorldTypes.h"

class UTreeGeometryComponent;
struct FCombatSupportSample;
struct FCombatWoodQuery;
struct FCombatWoodHit;

struct FTreeMotionQuery
{
    static bool CheckSupportChange(const UTreeGeometryComponent& Body,TConstArrayView<FCombatSupportSample> Bodies);
    static ETreeBlock CheckSweptMotion(UTreeGeometryComponent& Body,const FTreeMotionSample& Path,
        TConstArrayView<FCombatSupportSample> Bodies,double ToleranceCm);
    static bool Projectile(const FCombatWoodQuery& Query,const FTreeMotionSample& Path,TArray<FCombatWoodHit>& Out);
    static bool MayCross(const UTreeGeometryComponent& A,const FTreeMotionSample& First,
        const UTreeGeometryComponent& B,const FTreeMotionSample& Second,double ToleranceCm);
    static bool FindSupport(UTreeGeometryComponent& Body,FVector Up,double SearchCm,double& DropCm,FVector& PointCm);
};
