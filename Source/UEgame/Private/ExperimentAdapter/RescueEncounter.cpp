#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Trees/TreeWorldComponent.h"

void AExperimentWorldDirector::ReleaseEncounter()
{
    if (CombatWorld) CombatWorld->StopRun();
    if (Encounter) Encounter->StopRun();
    bAftermathPending=false;
}

void AExperimentWorldDirector::RefreshEncounter()
{
    if (!UsesEncounter() || !PlayerCharacter.IsValid() || !SpatialRoot.IsValid() ||
        Encounter->IsReady() || !Adapter.IsValid()) return;
    using Phase=experiment::ExperimentPhase;
    const auto State=Adapter->View();
    if (!State || State->phase==Phase::Ended) return;
    const auto Key=PlayerCharacter->PlayerMovement()->GetMotionKey();
    const auto Nav=WorldNavigation->GetBinding();
    if (Key.Run!=BindingRun || Key.RecoveryGeneration!=State->recoveryGeneration ||
        Nav.Run!=Key.Run || !Nav.Epoch || Nav.WorldGeneration!=Key.RecoveryGeneration ||
        Nav.SpatialRevision!=Key.SpatialRevision) return;
    // The navigation backend must exist before the tree collision can be
    // submitted. Its next published revision includes those obstacles.
    if (!bLandscapeStarted)
    {
        if (!WorldNavigation->GetPublishedRevision()) return;
        bLandscapeStarted=true;
        bLandscapeFailed=!PrepareLandscape(Key.Run,Key.RecoveryGeneration);
    }
    if (bLandscapeFailed || !WorldNavigation->GetPublishedRevision()) return;
    const auto& Runtime=Environment->ReadEnvironment();
    if (Runtime.Lease.Recovery!=Key.RecoveryGeneration) return;
    if (State->phase==Phase::Revisit)
    {
        if (!CombatWorld->IsCombatReady()) BindTownCombat();
        return;
    }
    if (State->phase==Phase::TimeSkip && (Runtime.Lease.Epoch!=1 || Runtime.Mode==EEnvironmentMode::Sealed)) return;
    auto* Data=EncounterConfig.LoadSynchronous();
    auto* CombatData=CombatConfig.LoadSynchronous();
    if (!Data || !CombatData) return;

    FCombatWorldBindings In;
    In.PlayerKey=Key;
    In.SwordEntity=20;
    In.ReserveProjectile=[World=TWeakObjectPtr<UExperimentCombatWorldComponent>(CombatWorld)]()->uint64
    {
        return World.IsValid() ? World->GetCheckpointParticipant().NextProjectile() : 0;
    };
    const auto& Lease=Runtime.Lease;
    if (Lease.Run!=Key.Run || Lease.Epoch!=1) return;
    // An old-era settlement has its own driver. Combat is present only
    // to restore the stationary roster and its pre-settlement support.
    if (Runtime.Mode==EEnvironmentMode::Settling) In.Environment.CutLimitCm=Forest->GetCutLimitCm();
    else if (!Environment->BindCombat(In.Environment)) return;
    if (!Encounter->BindRun(*PlayerCharacter.Get(),*SpatialRoot.Get(),*WorldNavigation,*Data,*CombatData,In) ||
        !BindRescueCombat(MoveTemp(In))) ReleaseEncounter();
}

void AExperimentWorldDirector::ObserveEncounter()
{
    if (!UsesEncounter() || !Encounter->IsReady() || CombatWorld->IsAdvancingCombat() || bAftermathPending) return;
    const auto State=Adapter->View();
    if (!State || State->threatDiscoveredAt || !Adapter->NextSequence || Adapter->NextSequence==MAX_uint64) return;
    const auto* Data=EncounterConfig.Get();
    auto* PC=Cast<AExperimentPlayerController>(PlayerCharacter->GetController());
    auto* Child=Encounter->GetChild();
    if (!Data || !PC || !PC->HasGameplayControl() || !PC->PlayerCameraManager || !Child ||
        FVector::Dist(PlayerCharacter->GetActorLocation(),Child->GetActorLocation())>Data->DiscoveryMeters*100.) return;
    int32 Width=0,Height=0;
    PC->GetViewportSize(Width,Height);
    const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
    auto VisibleAt=[&](ACharacter& Target,const FVector& Point)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(EncounterObservation),true,PlayerCharacter.Get());
        Params.AddIgnoredActor(&Target);
        FVector2D Screen;
        return PC->ProjectWorldLocationToScreen(Point,Screen,true) && Screen.X>=0. && Screen.Y>=0. &&
            Screen.X<Width && Screen.Y<Height && !GetWorld()->LineTraceTestByChannel(
                Eye,Point,ECC_Visibility,Params);
    };
    auto Visible=[&](ACharacter& Target)
    {
        const FVector Up=Target.GetActorUpVector()*Target.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        return VisibleAt(Target,Target.GetActorLocation()) || VisibleAt(Target,Target.GetActorLocation()+Up*.65);
    };
    const auto* Life=Child->FindComponentByClass<UExperimentCombatantComponent>();
    if (!Life) return;
    if (!Life->IsAlive())
    {
        const auto* Fallen=Cast<AEncounterChild>(Child);
        FVector Torso,Head;
        if (!Fallen || !Fallen->GetAftermathPoints(Torso,Head) ||
            (!VisibleAt(*Child,Torso) && !VisibleAt(*Child,Head))) return;
        // Consume the observation request here. The next ordinary combat batch
        // supplies its stable snapshot, preserving the world's single batch cursor.
        auto& Session=*Adapter->Session;
        const auto Effects=Session.NotifyAftermathObserved({Adapter->NextContext(BindingRun)});
        if (Effects.accepted && Effects.commands.size()==1 &&
            Effects.commands.front().kind==experiment::EffectKind::RequestStableSnapshot &&
            Session.TryConsumeEffect(Effects.commands.front())) bAftermathPending=true;
        return;
    }
    if (!Visible(*Child)) return;
    for (auto* Agent:Encounter->GetGoblins())
    {
        const auto* Vital=Agent->FindComponentByClass<UExperimentCombatantComponent>();
        if (Vital && Vital->IsAlive() && Visible(*Agent))
        {
            Adapter->DiscoverThreat(this,BindingRun,State->recoveryGeneration);
            return;
        }
    }
}
