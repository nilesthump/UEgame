#pragma once
#include "Components/ActorComponent.h"
#include "World/Trees/TreeWorldTypes.h"
#include "TreeMotionComponent.generated.h"

class UTreeGeometryConfig;
struct FCombatSupportSample;

UCLASS()
class UTreeMotionComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UTreeMotionComponent();
    bool PlanMotionSegment(double Seconds,const UTreeGeometryConfig& Config,
        FVector CenterCm,double RadiusCm,TConstArrayView<FCombatSupportSample> Bodies,
        FTreeMotionSample& Out) const;
    const FTreeMotionState& CaptureMotion() const { return State; }
    void CommitMotionSegment(const FTreeMotionState& Next) { State=Next; }
    void StopMotion() { State={}; }
private:
    FTreeMotionState State;
};
