#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinAIController.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Goblin/GoblinDataMapper.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Combat/ExperimentCombatWorldComponent.h"

UEncounterBehaviorComponent::UEncounterBehaviorComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
    PrimaryComponentTick.TickGroup=TG_PrePhysics;
}

ACharacter* UEncounterBehaviorComponent::GetChild() const { return Child.Get(); }

TArray<ACharacter*> UEncounterBehaviorComponent::GetGoblins() const
{
    TArray<ACharacter*> Result;
    for (const auto& Agent:Goblins) if (Agent.IsValid()) Result.Add(Agent.Get());
    return Result;
}

bool UEncounterBehaviorComponent::IsReady() const
{
    if (!IsValid(Data) || uint64(Data->Revision)!=Revision || !Hero.IsValid() || !Spatial.IsValid() ||
        !Nav.IsValid() || !CombatWorld.IsValid() || !CombatWorld->IsCombatReady() || !Gameplay || !Clock ||
        !Child.IsValid() || Child->Life->GetBinding().Entity!=2 || Goblins.Num()!=5 ||
        Hero->PlayerMovement()->GetMotionKey()!=PlayerKey) return false;
    const auto Map=Nav->GetBinding();
    if (!Map.Epoch || Map.Run!=PlayerKey.Run || Map.SpatialRevision!=PlayerKey.SpatialRevision ||
        Map.WorldGeneration!=PlayerKey.RecoveryGeneration) return false;
    uint64 Entity=3;
    for (const auto& Agent:Goblins)
    {
        if (!Agent.IsValid() || !Agent->Driver() || Agent->Driver()->GetPawn()!=Agent.Get() ||
            Agent->Motion()->GetMotionKey()!=Agent->Life->GetBinding() ||
            Agent->Life->GetBinding().Entity!=Entity++) return false;
    }
    return true;
}

ACharacter* UEncounterBehaviorComponent::CurrentActor() const
{
    if (Cursor.target==experiment::EncounterTarget::Player) return Hero.Get();
    if (Cursor.target==experiment::EncounterTarget::Child) return Child.Get();
    return nullptr;
}

FCombatTarget UEncounterBehaviorComponent::Current() const
{
    const auto* Actor=CurrentActor();
    const auto* Life=Actor ? Actor->FindComponentByClass<UExperimentCombatantComponent>() : nullptr;
    return {Life ? Life->GetBinding() : FSphericalMotionKey{},Cursor.revision};
}

void UEncounterBehaviorComponent::EvaluateTarget(uint64 Directed)
{
    const auto* Frame=Spatial->GetResolvedFrameForRun(PlayerKey.Run,PlayerKey.RecoveryGeneration,PlayerKey.SpatialRevision);
    const auto* PlayerLife=Hero->FindComponentByClass<UExperimentCombatantComponent>();
    if (!Frame || !PlayerLife) return;
    const auto Observation=FGoblinDataMapper::Observe(*Frame,EventCenter,Hero->GetActorLocation(),Data->LeaveMeters,
        Child->Life->IsAlive(),PlayerLife->IsAlive(),Directed);
    const auto Updated=experiment::GoblinRules::EvaluateTarget(Cursor,Observation);
    if (!Updated) return;
    const bool Changed=Updated->revision!=Cursor.revision;
    Cursor=*Updated;
    if (Changed)
        for (const auto& Agent:Goblins) Agent->Behavior->Retire();
}

UGoblinBehaviorComponent* UEncounterBehaviorComponent::Resolve(FSphericalMotionKey Key) const
{
    for (const auto& Agent:Goblins)
        if (Agent.IsValid() && Agent->Life->GetBinding()==Key) return Agent->Behavior;
    return nullptr;
}

FCombatEncounterPort UEncounterBehaviorComponent::MakePort()
{
    const TWeakObjectPtr<UEncounterBehaviorComponent> Weak(this);
    const auto Valid=[Weak,Key=PlayerKey]()
    {
        return Weak.IsValid() && !Weak->bFrozen && Weak->PlayerKey==Key && Weak->IsReady();
    };
    FCombatEncounterPort Port;
    Port.Current=[Weak,Valid](){ return Valid() ? Weak->Current() : FCombatTarget{}; };
    Port.OnDirected=[Weak,Valid](const FCombatExecution& Execution)
    {
        if (!Valid() || !Execution.bDirected || !Execution.Action || !Weak->Gameplay() ||
            Execution.Input.run!=Weak->PlayerKey.Run ||
            Execution.Input.recoveryGeneration!=Weak->PlayerKey.RecoveryGeneration) return;
        // CombatWorld immediately cancels stale windups after this callback.
        Weak->EvaluateTarget(Execution.Action);
    };
    Port.CanStart=[Weak,Valid](FSphericalMotionKey Key,FCombatTarget Target,FVector Aim,experiment::DodgeThreatKind Kind)
    {
        if (!Valid() || Weak->Current()!=Target) return false;
        const auto* Agent=Weak->Resolve(Key);
        const auto* Victim=Weak->CurrentActor();
        const auto Now=Weak->Clock();
        return Agent && Victim && Now && Agent->CanStart(*Victim,Aim,Kind,Now->engineWorldSeconds);
    };
    Port.Resolved=[Weak,Valid](FSphericalMotionKey Key,FCombatTarget Target,experiment::DodgeThreatKind Kind,bool Accepted)
    {
        if (!Valid() || Weak->Current()!=Target) return;
        auto* Agent=Weak->Resolve(Key);
        const auto Now=Weak->Clock();
        if (Agent && Now) Agent->Resolved(Kind,Accepted,Now->engineWorldSeconds);
    };
    return Port;
}

void UEncounterBehaviorComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTick)
{
    Super::TickComponent(DeltaTime,TickType,ThisTick);
    if (bFrozen) return;
    const auto Time=IsReady() && Gameplay() ? Clock() : std::nullopt;
    if (!Time)
    {
        // Combat can end a witnessed rescue after our final active tick.
        // Publish the terminal pose without advancing the living animation.
        if (Child.IsValid()) Child->ShowCondition(0.f);
        if (bStarted)
            for (const auto& Agent:Goblins) if (Agent.IsValid()) Agent->Behavior->Retire();
        return;
    }
    TGuardValue<bool> DecisionGuard(bDeciding,true);
    const double Now=Time->engineWorldSeconds;
    EvaluateTarget(0);
    Child->ShowCondition(DeltaTime);
    for (int32 Index=0;Index<Goblins.Num();++Index)
    {
        auto& Agent=*Goblins[Index].Get();
        if (!bStarted)
            Agent.Behavior->Cursor.Cadence.eligibleAt=Now+Data->FirstStrikeSeconds+Data->InitialSpacingSeconds*Index;
        Agent.ShowCondition();
        Agent.Behavior->Decide(CurrentActor(),Cursor.target==experiment::EncounterTarget::Player,Now,DeltaTime);
    }
    bStarted=true;
}
