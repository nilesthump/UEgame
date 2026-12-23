#pragma once
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "Combat/CombatDataMapper.h"
#include "ExperimentCombatantComponent.generated.h"

class UExperimentCombatConfig;
class UExperimentCombatWorldComponent;
class FCombatCheckpointParticipant;

struct FCombatantRuntime
{
    experiment::CombatantState State;
    double StaggerUntil{};
    uint64 LaunchSerial{}, ConsumedLaunch{};
};

UCLASS()
class UExperimentCombatantComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    bool ResetForRun(FSphericalMotionKey InKey,experiment::CombatRole Role,const UExperimentCombatConfig& Config);
    void StopRun();
    FSphericalMotionKey GetBinding() const { return Binding; }
    const FCombatantRuntime& CaptureState() const { return Runtime; }
    bool IsAlive() const { return Runtime.State.health>0; }
    bool IsStaggered(double Now) const { return Now<Runtime.StaggerUntil; }
    bool IsAirborneAfterParry() const { return Runtime.LaunchSerial!=Runtime.ConsumedLaunch; }
    bool CanReceiveLaunch() const;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class UExperimentCombatWorldComponent;
    friend class FCombatCheckpointParticipant;
    FSphericalMotionKey Binding;
    FCombatantRuntime Runtime;
    struct FStandingResponses
    {
        ECollisionResponse Pawn{},Camera{},Visibility{};
    };
    std::optional<FStandingResponses> Standing;
    void UpdateBodyResponses(bool bFallen);
    std::optional<experiment::LandingSnapshot> PendingLanding;
    UFUNCTION() void RecordLanding(const FHitResult& Hit);
    bool SettleLanding(const UExperimentCombatConfig& Config);
    void ApplyPlan(double Damage,double StaggerUntil,const FVector& LaunchVelocity);
};
