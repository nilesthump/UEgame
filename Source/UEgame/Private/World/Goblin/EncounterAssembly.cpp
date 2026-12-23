#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinAIController.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Goblin/GoblinDataMapper.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

bool UEncounterBehaviorComponent::Spawn(ASphericalWorldRoot& Root,UExperimentCombatConfig& CombatConfig)
{
    const auto& K=PlayerKey;
    const auto* F=Root.GetResolvedFrameForRun(K.Run,K.RecoveryGeneration,K.SpatialRevision);
    if (!F) return false;
    using Map=FGoblinDataMapper;
    const FVector Center=Map::Centimeters(F->centerMeters);
    const FVector East=Map::ToVector(F->east);
    for (int32 Index=0;Index<6;++Index)
    {
        const double Angle=UE_DOUBLE_TWO_PI*double(Index-1)/5.;
        const FVector2D Offset=Index ? FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*Data->RingMeters :
            FVector2D::ZeroVector;
        const auto P=Data->EventMeters+Offset;
        const FVector Up=Map::SpawnNormal(*F,P);
        const FVector Point=Center+Up*(F->radiusMeters*100.);
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByObjectType(Hit,Point+Up*200.,Point-Up*200.,
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(GoblinSpawn),false)) ||
            Hit.GetComponent()!=Root.GetSurface()) return false;
        if (!Index) EventCenter=Hit.ImpactPoint;
        FSphericalMotionKey Key=K;
        Key.Entity=2+Index;
        const FVector Forward=Index ? EventCenter-Hit.ImpactPoint : -East;
        const FTransform Transform(FRotationMatrix::MakeFromZX(Up,Forward).ToQuat(),
            Hit.ImpactPoint+Up*(Index ? 91. : 59.));
        FActorSpawnParameters Params;
        Params.Owner=GetOwner();
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
        if (!Index)
        {
            auto* Person=GetWorld()->SpawnActor<AEncounterChild>(AEncounterChild::StaticClass(),Transform,Params);
            if (!Person) return false;
            Child=Person;
            Person->ConfigureVisuals(*Data);
            auto* Move=CastChecked<USphericalCharacterMovementComponent>(Person->GetCharacterMovement());
            if (!Move->BindMotionContext(Key,Root) ||
                !Person->Life->ResetForRun(Key,experiment::CombatRole::Child,CombatConfig)) return false;
            continue;
        }
        auto* Agent=GetWorld()->SpawnActor<AGoblinCharacter>(AGoblinCharacter::StaticClass(),Transform,Params);
        if (!Agent) return false;
        Goblins.Add(Agent);
        Agent->ConfigureVisuals(*Data);
        Agent->SpawnDefaultController();
        auto* Driver=Agent->Driver();
        auto* Move=Agent->Motion();
        if (!Driver || Driver->GetPawn()!=Agent || !Move->BindMotionContext(Key,Root,Data->Speeds) ||
            !Agent->Life->ResetForRun(Key,experiment::CombatRole::Goblin,CombatConfig)) return false;
        Driver->Follower()->AddTickPrerequisiteComponent(this);
        Move->AddTickPrerequisiteComponent(Driver->Follower());
    }
    return true;
}

bool UEncounterBehaviorComponent::BindRun(AExperimentCharacter& Player,ASphericalWorldRoot& Root,
    USphericalNavigationComponent& Navigation,UGoblinConfig& Config,UExperimentCombatConfig& CombatConfig,
    FCombatWorldBindings& Bindings)
{
    const auto Key=Player.PlayerMovement()->GetMotionKey();
    const auto Chart=Navigation.GetBinding();
    if (Data || !IsRegistered() || !Config.ValidateValues() || !Bindings.Participants.IsEmpty() ||
        !Player.IsBoundToRoot(&Root) || Key.Entity!=1 || !Chart.Epoch || Chart.Run!=Key.Run ||
        Chart.SpatialRevision!=Key.SpatialRevision || Chart.WorldGeneration!=Key.RecoveryGeneration ||
        Navigation.GetWorld()!=GetWorld() || Root.GetWorld()!=GetWorld()) return false;
    Hero=&Player;
    Spatial=&Root;
    Nav=&Navigation;
    Data=&Config;
    Revision=uint64(Config.Revision);
    PlayerKey=Key;
    if (!Spawn(Root,CombatConfig)) { StopRun(); return false; }
    Checkpoint.BeginBinding(Key);
    Bindings.Participants.Add({Child->Life->GetBinding(),Child.Get(),0});
    for (const auto& Agent:Goblins)
    {
        const auto ActorKey=Agent->Life->GetBinding();
        Bindings.Participants.Add({ActorKey,Agent.Get(),ActorKey.Entity+18});
    }
    Bindings.Encounter=MakePort();
    return true;
}

void UEncounterBehaviorComponent::BindClock(TFunction<bool()> InGameplay,
    TFunction<std::optional<experiment::ExperimentMoment>()> InClock)
{
    Gameplay=MoveTemp(InGameplay);
    Clock=MoveTemp(InClock);
}

bool UEncounterBehaviorComponent::ConnectCombat(UExperimentCombatWorldComponent& Combat)
{
    if (!Data || CombatWorld.IsValid() || !Gameplay || !Clock || !Combat.IsCombatReady()) return false;
    for (const auto& Agent:Goblins)
    {
        if (!Agent.IsValid()) return false;
        const auto Key=Agent->Life->GetBinding();
        if (!Combat.BindUnarmed(Key,Agent->Punch->Bind(Key,*Data))) return false;
        Agent->Behavior->Bind(*Agent.Get(),*Data,*Nav.Get(),Combat);
    }
    CombatWorld=&Combat;
    SetComponentTickEnabled(true);
    return IsReady();
}

void UEncounterBehaviorComponent::StopRun()
{
    SetComponentTickEnabled(false);
    for (const auto& Agent:Goblins)
    {
        if (!Agent.IsValid()) continue;
        Agent->Behavior->Retire();
        if (auto* Driver=Agent->Driver()) { Driver->UnPossess(); Driver->Destroy(); }
        Agent->Destroy();
    }
    if (Child.IsValid()) Child->Destroy();
    Child.Reset();
    Goblins.Reset();
    Data=nullptr;
    Hero.Reset();
    Nav.Reset();
    Spatial.Reset();
    CombatWorld.Reset();
    Clock={};
    Gameplay={};
    PlayerKey={};
    Cursor={};
    Revision=0;
    bStarted=bFrozen=false;
}

void UEncounterBehaviorComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    StopRun();
    Super::EndPlay(Reason);
}
