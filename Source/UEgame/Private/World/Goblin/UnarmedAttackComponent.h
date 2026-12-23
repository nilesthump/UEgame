#pragma once
#include "Combat/CombatWorldBindings.h"
#include "UnarmedAttackComponent.generated.h"

class UGoblinConfig;
struct FGoblinPunch
{
    experiment::CombatActionKey Action;
    uint64 TargetRevision{};
    FVector Aim{};
    double Elapsed{};
    std::vector<experiment::CombatEntityKey> Damaged;
};

UCLASS()
class UUnarmedAttackComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    FCombatUnarmedPort Bind(FSphericalMotionKey Key,UGoblinConfig& Data);
    ECombatAttackPhase Phase() const;
    FCombatSegment Sample(FVector Center,double Dt) const;
private:
    friend class FGoblinCheckpointParticipant;
    UPROPERTY() TObjectPtr<UGoblinConfig> Config;
    TOptional<FGoblinPunch> Runtime;
    double PhaseEnd() const;
    void Advance(double Dt);
};
