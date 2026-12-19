#pragma once
#include "GameFramework/Actor.h"
#include "Combat/CombatContactSampler.h"
#include "Combat/WeaponCutProgress.h"
#include "ExperimentWeapon.generated.h"

class UExperimentCombatConfig;
class ACharacter;
class UStaticMeshComponent;
struct FWeaponSwingRuntime
{
    experiment::CombatActionKey Action;
    FVector Aim{}, Axis{};
    double Elapsed{};
    uint64 TargetRevision{};
    bool bVertical{};
    std::vector<experiment::CombatEntityKey> Damaged;
    FWeaponCutProgress Cut;
};

struct FWeaponRuntime
{
    uint64 Entity{};
    experiment::CombatEntityKey Bearer;
    bool bClub{}, bDropped{}, bResting{};
    FVector DropVelocity{};
    FCombatSegment Segment;
    TOptional<FWeaponSwingRuntime> Swing;
};

UCLASS()
class AExperimentWeapon final : public AActor
{
    GENERATED_BODY()
public:
    AExperimentWeapon();
    const FWeaponRuntime& ReadWeapon() const { return Runtime; }
    FCombatSegment SampleMotion(FVector Center,double Dt) const;
    double AngularTravel(double Dt) const;
    ECombatAttackPhase Phase() const;
    double PhaseEnd() const;
    double Remaining() const;
private:
    friend class UExperimentCombatWorldComponent;
    friend class FCombatCheckpointParticipant;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY(Transient) TObjectPtr<UExperimentCombatConfig> Config;
    TWeakObjectPtr<ACharacter> Bearer;
    FWeaponRuntime Runtime;
    bool InitializeWeapon(uint64 Entity,experiment::CombatEntityKey Key,ACharacter& Character,
        UExperimentCombatConfig& Data,bool bClub);
    bool TryStartSwing(experiment::CombatActionKey Action,FVector Aim,FVector Up,bool bVertical,double CutLimitCm,
        uint64 TargetRevision=0);
    void CommitAdvance(FVector Center,double Dt);
    void CommitContact(experiment::CombatEntityKey Target);
    void Drop(FVector Velocity);
    void AdvanceDrop(FVector Gravity,double Dt);
    bool TryAttach(ACharacter& Character,double ReachCm);
    void Display();
};
