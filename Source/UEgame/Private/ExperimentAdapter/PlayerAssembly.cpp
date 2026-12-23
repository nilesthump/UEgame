#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "ExperimentAdapter/BootstrapGameMode.h"
#include "ExperimentAdapter/BootstrapPlayerController.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Engine/World.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/PlayerCheckpointParticipant.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeWorldComponent.h"

bool AExperimentWorldDirector::UsesPlayerPawn() const
{
    return !bEncounterFixture && GetWorld() && GetWorld()->GetAuthGameMode<ABootstrapGameMode>();
}

void AExperimentWorldDirector::RefreshPlayerAssembly()
{
    if (!UsesPlayerPawn() || !Adapter.IsValid() || !Adapter->IsCurrentBinding(this, BindingRun)) return;
    auto* PC = Cast<ABootstrapPlayerController>(GetWorld()->GetFirstPlayerController());
    auto* Character = PC && PC->IsLocalController() ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
    if (PlayerCharacter.Get() != Character) ReleasePlayerAssembly();
    const auto View = Adapter->View();
    auto* Root = GetSpatialRoot();
    if (!Character || !Root || !View || View->phase == experiment::ExperimentPhase::Ended ||
        !Root->GetResolvedFrameForRun(BindingRun, View->recoveryGeneration, Root->GetSpatialRevision())) return;
    const auto Current = Character->PlayerMovement()->GetMotionKey();
    if (PlayerCharacter.Get() == Character && Character->IsBoundToRoot(Root) && Current.Run == BindingRun &&
        Current.RecoveryGeneration == View->recoveryGeneration && Current.SpatialRevision == Root->GetSpatialRevision())
    {
        if (!PC->IsPlayerControlReady()) PC->RefreshPlayerBindings();
        return;
    }
    if (PlayerCharacter.IsValid()) ReleaseEncounter();
    if (!PlayerConfig)
        PlayerConfig = LoadObject<UExperimentPlayerConfig>(nullptr,
            TEXT("/Game/UEgame/Player/DA_ExperimentPlayer.DA_ExperimentPlayer"));
    auto* Vital=Character->FindComponentByClass<UExperimentCombatantComponent>();
    auto* CombatData=CombatConfig.LoadSynchronous();
    if (!PlayerConfig || !Vital || !Vital->IsRegistered() || !CombatData || !CombatData->ValidateValues() ||
        PlayerBindingRevision == MAX_uint64) return;
    const uint64 LocalPlayerEntity = FPlayerCheckpointParticipant::GetEntityVersion().entity;
    const FSphericalMotionKey Key{BindingRun, LocalPlayerEntity, ++PlayerBindingRevision,
        Root->GetSpatialRevision(), View->recoveryGeneration};
    const TWeakObjectPtr<AExperimentWorldDirector> DirectorRef(this);
    const TWeakObjectPtr<UExperimentSubsystem> Host = Adapter;
    auto Gameplay = [DirectorRef, Host, Key]() {
        if (!DirectorRef.IsValid() || !Host.IsValid() || !Host->IsCurrentBinding(DirectorRef.Get(), Key.Run) ||
            !Host->AllowsGameplay()) return false;
        const auto State = Host->View();
        using Phase = experiment::ExperimentPhase;
        return State && State->recoveryGeneration == Key.RecoveryGeneration &&
            (State->phase == Phase::Rescue || State->phase == Phase::Revisit);
    };
    auto Clock = [DirectorRef, Host, Key]() -> std::optional<double> {
        if (!DirectorRef.IsValid() || !Host.IsValid() || !Host->IsCurrentBinding(DirectorRef.Get(), Key.Run)) return {};
        const auto Time = Host->SampleBranchClock();
        return Time ? std::optional<double>(Time->engineWorldSeconds) : std::nullopt;
    };
    const bool bBound = Character->GetCheckpointParticipant().IsRestoring()
        ? Character->BindForRestore(Key, *Root, *PlayerConfig, MoveTemp(Gameplay), MoveTemp(Clock))
        : Character->ResetForRun(Key, *Root, *PlayerConfig, MoveTemp(Gameplay), MoveTemp(Clock));
    if (bBound)
    {
        if (!Vital->ResetForRun(Key,experiment::CombatRole::Player,*CombatData))
        {
            Character->ReleasePlayerBinding();
            return;
        }
        PlayerCharacter = Character;
        if (UsesEncounter())
        {
            TWeakObjectPtr<UTreeWorldComponent> Stand(Forest);
            Character->GetCheckpointParticipant().IdentifySupport=[Stand](const UPrimitiveComponent& Surface)
                ->std::optional<experiment::material::GeometryKey>
            {
                auto* Actor=Cast<ATreeMaterialActor>(Surface.GetOwner());
                if (!Stand.IsValid() || !IsValid(Actor) || Actor->Geometry()!=&Surface) return {};
                const auto Id=Actor->CaptureMaterial().Key;
                if (Stand->FindMaterialActor(Id.entity)!=Actor) return {};
                return Id;
            };
        }
        PC->SetViewTarget(Character);
    }
}

void AExperimentWorldDirector::ReleasePlayerAssembly()
{
    ReleaseEncounter();
    if (auto* Character = PlayerCharacter.Get()) Character->ReleasePlayerBinding();
    PlayerCharacter.Reset();
}
