#pragma once
#include "World/Goblin/GoblinCheckpointParticipant.h"
#include "EncounterBehaviorComponent.generated.h"

class AEncounterChild;
class AExperimentCharacter;
class ASphericalWorldRoot;
class UExperimentCombatConfig;

UCLASS()
class UEncounterBehaviorComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UEncounterBehaviorComponent();
    bool BindRun(AExperimentCharacter& Player,ASphericalWorldRoot& Root,USphericalNavigationComponent& Navigation,
        UGoblinConfig& Config,UExperimentCombatConfig& CombatConfig,FCombatWorldBindings& Bindings);
    void BindClock(TFunction<bool()> InGameplay,TFunction<std::optional<experiment::ExperimentMoment>()> InClock);
    bool ConnectCombat(UExperimentCombatWorldComponent& Combat);
    bool IsReady() const;
    void StopRun();
    ACharacter* GetChild() const;
    TArray<ACharacter*> GetGoblins() const;
    FGoblinCheckpointParticipant& GetCheckpointParticipant() { return Checkpoint; }
    const experiment::GoblinTargetCursor& ReadTarget() const { return Cursor; }
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTick) override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class FGoblinCheckpointParticipant;
    FGoblinCheckpointParticipant Checkpoint{*this};
    UPROPERTY(Transient) TObjectPtr<UGoblinConfig> Data;
    TWeakObjectPtr<AExperimentCharacter> Hero;
    TWeakObjectPtr<ASphericalWorldRoot> Spatial;
    TWeakObjectPtr<USphericalNavigationComponent> Nav;
    TWeakObjectPtr<UExperimentCombatWorldComponent> CombatWorld;
    TWeakObjectPtr<AEncounterChild> Child;
    TArray<TWeakObjectPtr<AGoblinCharacter>> Goblins;
    FSphericalMotionKey PlayerKey;
    TFunction<bool()> Gameplay;
    TFunction<std::optional<experiment::ExperimentMoment>()> Clock;
    experiment::GoblinTargetCursor Cursor;
    FVector EventCenter{};
    uint64 Revision{};
    bool bStarted{},bFrozen{},bDeciding{};
    bool Spawn(ASphericalWorldRoot& Root,UExperimentCombatConfig& CombatConfig);
    ACharacter* CurrentActor() const;
    FCombatTarget Current() const;
    void EvaluateTarget(uint64 Directed);
    FCombatEncounterPort MakePort();
    UGoblinBehaviorComponent* Resolve(FSphericalMotionKey Key) const;
};
