#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Environment/EnvironmentTransitionComponent.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Revisit/RevisitConfig.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"

bool AExperimentWorldDirector::BeginEraChange(const experiment::ExperimentEffect& Effect)
{
    if (!Effect.requestId || Effect.phase!=experiment::ExperimentPhase::TimeSkip ||
        Effect.recoveryGeneration==MAX_uint64 || !RevisitContent) return false;
    SkipToken=Effect.requestId;
    SkipGeneration=Effect.recoveryGeneration+1;
    bResumeEra=Effect.kind==experiment::EffectKind::ResumeTimeSkip;
    bSettlementStarted=bLayoutPublished=bEnvironmentReported=bTownReported=false;
    PlacementFrame=0;
    TransitionStep=ETransitionStep::FadeOut;
    return true;
}

bool AExperimentWorldDirector::StartSettlement()
{
    auto Lease=Environment->ReadEnvironment().Lease;
    if (Lease.Run!=BindingRun || Lease.Recovery!=SkipGeneration-1 || Lease.Generation==MAX_uint64) return false;
    ++Lease.Generation;
    TArray<FCombatSupportSample> Supports;
    if (Lease.Epoch==1 && Environment->ReadEnvironment().Mode!=EEnvironmentMode::Sealed)
    {
        if (!Encounter->IsReady() || !PlayerCharacter.IsValid()) return false;
        auto Actors=Encounter->GetGoblins();
        Actors.Add(Encounter->GetChild());
        Actors.Add(PlayerCharacter.Get());
        for (auto* Actor:Actors)
        {
            const auto* Life=Actor->FindComponentByClass<UExperimentCombatantComponent>();
            const auto* Motion=Cast<USphericalCharacterMovementComponent>(Actor->GetCharacterMovement());
            if (!Life || !Motion || !Actor->GetCapsuleComponent()) return false;
            if (!Life->IsAlive()) continue;
            const auto Body=FCombatSegment::Body(*Actor->GetCapsuleComponent());
            FFindFloorResult Floor;
            if (Motion->IsMovingOnGround() || Motion->MovementMode==MOVE_Custom)
                Motion->FindFloor(Actor->GetActorLocation(),Floor,false);
            UPrimitiveComponent* Support=Floor.IsWalkableFloor() &&
                Floor.GetDistanceToFloor()<=UCharacterMovementComponent::MAX_FLOOR_DIST ?
                Floor.HitResult.GetComponent() : nullptr;
            Supports.Add({Motion->GetMotionKey(),Body,Body,Support});
        }
    }
    if (!bResumeEra) return Era->BeginSettlement(*Environment,SkipToken,Lease,Supports);
    if (Lease.Epoch!=2) return Era->ResumeAfterRecovery(*Environment,SkipToken,Lease,Supports,*WorldNavigation);
    const auto Branch=Adapter->LockedRescueMethod(this,BindingRun);
    const auto& State=Environment->ReadEnvironment();
    const auto* Scene=RevisitLayout->CapturePreparedLayout();
    if (!Branch || !Scene || !State.LayoutRevision) return false;
    const FRevisitLayoutJob Expected{BindingRun,State.Token,2,Lease.Recovery,State.LayoutRevision,2,531,532,*Branch};
    if (Scene->Job!=Expected || !Era->ResumeAfterRecovery(*Environment,SkipToken,Lease,Supports,*WorldNavigation))
        return false;
    return RevisitLayout->ResumeTransition(Expected,SkipToken);
}

bool AExperimentWorldDirector::PlaceTown()
{
    auto* Hero=PlayerCharacter.Get();
    auto* PC=Hero ? Cast<AExperimentPlayerController>(Hero->GetController()) : nullptr;
    const auto Branch=Adapter->LockedRescueMethod(this,BindingRun);
    const auto Lease=Environment->ReadEnvironment().Lease;
    if (!PC || !Branch || !SpatialRoot.IsValid() || Lease.Generation==MAX_uint64) return false;
    if (Era->GetStage()==EEnvironmentStage::PreparingLayout)
    {
        if (Encounter->GetChild()) ReleaseEncounter();
        const FRevisitLayoutJob Job{BindingRun,SkipToken,2,Lease.Recovery,1,2,531,532,*Branch};
        if (!RevisitLayout->PrepareLayout(Job,*SpatialRoot.Get(),*RevisitContent)) return false;
        if (!bLayoutPublished)
        {
            TArray<FSphericalObstacleUpdate> Obstacles;
            if (!RevisitLayout->AppendObstacles(Obstacles) ||
                !WorldNavigation->ApplyGeometry(WorldNavigation->GetBinding(),Obstacles)) return false;
            bLayoutPublished=true;
        }
        if (!Era->PrepareRevisit(SkipToken,{BindingRun,Lease.Recovery,2,Lease.Generation+1},
            Job.Revision,*WorldNavigation)) return false;
    }
    const auto* Scene=RevisitLayout->CapturePreparedLayout();
    const auto& Town=Environment->ReadEnvironment();
    if (!Scene || Scene->Job.Recovery!=Lease.Recovery || Scene->Job.Branch!=*Branch ||
        Scene->Job.Run!=BindingRun || Scene->Job.Token!=SkipToken || Town.Token!=SkipToken ||
        Scene->Job.Epoch!=Town.Lease.Epoch || Town.Lease.Epoch!=2 ||
        Scene->Job.Revision!=Town.LayoutRevision || !RevisitLayout->ValidateBindings()) return false;
    const FWorldAudioBinding Mix{BindingRun,Town.Lease.Epoch,Lease.Recovery};
    if (!WorldAudio || (WorldAudio->GetCheckpointBinding()!=Mix &&
        !WorldAudio->Bind(Mix,AudioConfig.LoadSynchronous(),Adapter->GetAudioSettings()))) return false;
    auto* Movement=Hero->PlayerMovement();
    const auto Rotation=Scene->PlayerFeet.GetRotation();
    const auto Up=Rotation.GetUpVector();
    const auto Center=Scene->PlayerFeet.GetLocation()+Up*(Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.);
    Hero->StopPlayerActions(EPlayerInterruption::Phase);
    Movement->StopMovementImmediately();
    Movement->ClearAccumulatedForces();
    Movement->SetGravityDirection(-Up);
    Hero->SetActorLocationAndRotation(Center,Rotation,false,nullptr,ETeleportType::TeleportPhysics);
    PC->SetControlRotation(Rotation.Rotator());
    PC->SetViewTarget(Hero);
    Movement->SetMovementMode(MOVE_Walking);
    Movement->FindFloor(Hero->GetActorLocation(),Movement->CurrentFloor,false);
    if (!Movement->IsMotionGrounded() || Movement->CurrentFloor.HitResult.GetComponent()!=SpatialRoot->GetSurface())
        return false;
    Hero->SetBase(Movement->CurrentFloor.HitResult.GetComponent());
    PlacementFrame=GFrameCounter;
    return UpdateLandscape();
}

bool AExperimentWorldDirector::HasTownControlBindings() const
{
    const auto* Hero=PlayerCharacter.Get();
    const auto* PC=Hero ? Cast<AExperimentPlayerController>(Hero->GetController()) : nullptr;
    const auto* Camera=PC ? Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager) : nullptr;
    const auto* Scene=RevisitLayout->CapturePreparedLayout();
    return Scene && Scene->Job.Run==BindingRun && Scene->Job.Token==SkipToken &&
        Scene->Job.Recovery==SkipGeneration-1 &&
        WorldAudio && WorldAudio->GetCheckpointBinding()==FWorldAudioBinding{BindingRun,Scene->Job.Epoch,Scene->Job.Recovery} &&
        Hero && Hero->IsBoundToRoot(SpatialRoot.Get()) && Hero->PlayerMovement()->IsMotionGrounded() &&
        PC && PC->GetPawn()==Hero && PC->HasGameplayBindings() && Camera && Camera->GetFinalAim() &&
        Camera->GetFinalAim()->GameFrame>PlacementFrame &&
        Camera->GetFinalAim()->Binding==Hero->PlayerMovement()->GetMotionKey() &&
        RevisitLayout->ValidateBindings() && Presentation->ValidateLayout(*RevisitContent,Scene->Job.Branch);
}

bool AExperimentWorldDirector::BindTownCombat()
{
    const auto* Scene=RevisitLayout->CapturePreparedLayout();
    if (!Scene || !RevisitLayout->ValidateBindings() || !PlayerCharacter.IsValid()) return false;
    const auto Key=PlayerCharacter->PlayerMovement()->GetMotionKey();
    if (Scene->Job.Run!=Key.Run || Scene->Job.Recovery!=Key.RecoveryGeneration ||
        Environment->ReadEnvironment().Lease.Epoch!=2) return false;
    FCombatWorldBindings In;
    In.PlayerKey=Key;
    In.bRevisit=true;
    In.SwordEntity=20;
    In.ReserveProjectile=[World=TWeakObjectPtr<UExperimentCombatWorldComponent>(CombatWorld)]()->uint64
    {
        return World.IsValid() ? World->GetCheckpointParticipant().NextProjectile() : 0;
    };
    for (const auto& TownRole:{Scene->Teacher,Scene->Crowd})
    {
        auto* Actor=TownRole==Scene->Teacher ? Scene->TeacherActor.Get() : Scene->CrowdActor.Get();
        if (!Actor) return false;
        In.Stories.Add({{Key.Run,TownRole.Entity,TownRole.Revision,Key.SpatialRevision,Key.RecoveryGeneration},
            Actor->ContactProxy()});
    }
    return Environment->BindCombat(In.Environment) && BindRescueCombat(MoveTemp(In));
}

bool AExperimentWorldDirector::BindTownDialogue()
{
    const TWeakObjectPtr<AExperimentWorldDirector> World(this);
    return Narrative->BindRevisit(*RevisitLayout,*Presentation,AudioConfig.LoadSynchronous(),
        [World](const experiment::media::MediaJob& Job,experiment::ExperimentMoment Moment)
        {
            auto* D=World.Get();
            auto* Host=D ? D->Adapter.Get() : nullptr;
            if (!Host || !Host->IsCurrentBinding(D,Job.key.runId) || !Host->AllowsGameplay() ||
                !Job.keyContent || !Host->NextSequence || Host->NextSequence==MAX_uint64) return;
            const auto Effects=Host->SubmitWorldReceipt(D,experiment::DeliveredContentReceipt{
                {Job.key.runId,Host->NextSequence++,Moment,Job.key.recoveryGeneration},
                *Job.keyContent,Job.key.playbackGeneration,
                experiment::DeliveryRecord{Job.mode,Job.policyRevision,Job.key.playbackGeneration,Job.key.recoveryGeneration}});
            if (!Effects.accepted) return;
            for (const auto& Effect:Effects.commands)
                if (!Host->DispatchWorldEffect(D,Effect)) return;
        });
}

void AExperimentWorldDirector::AdvanceEraChange()
{
    using Step=ETransitionStep;
    using Stage=EEnvironmentStage;
    using Ready=experiment::SkipMilestone;
    if (TransitionStep==Step::FadeOut)
    {
        if (!Presentation->BeginCover(SkipToken,SkipGeneration)) return;
        TransitionStep=Step::Covered;
    }
    if (TransitionStep==Step::Covered)
    {
        if (!Presentation->IsCovered(SkipToken,SkipGeneration)) return;
        if (!bSettlementStarted)
        {
            if (!StartSettlement()) return;
            bSettlementStarted=true;
        }
        if (Era->GetStage()==Stage::SettlingOldEra && !Era->PumpSettlement(SkipToken,SkipGeneration-1)) return;
        if (Era->GetStage()!=Stage::PreparingLayout && Era->GetStage()!=Stage::WaitingReady) return;
        if (!PlaceTown()) return;
        TransitionStep=Step::PrepareTown;
    }
    if (TransitionStep==Step::PrepareTown)
    {
        if (!Presentation->IsCovered(SkipToken,SkipGeneration) || !HasTownControlBindings() ||
            !Era->PollEnvironmentReady(SkipToken,SkipGeneration-1,*WorldNavigation)) return;
        // Bind against Standby while input and the environment port are still gated.
        if (!CombatWorld->IsCombatReady() && !BindTownCombat()) return;
        if (!bEnvironmentReported)
            bEnvironmentReported=Adapter->ReportSkipReady(this,BindingRun,SkipToken,Ready::EnvironmentSettled);
        if (!bEnvironmentReported) return;
        if (!bTownReported) bTownReported=Adapter->ReportSkipReady(this,BindingRun,SkipToken,Ready::TownPrepared);
        if (!bTownReported || !Presentation->BeginReveal(SkipToken,SkipGeneration)) return;
        TransitionStep=Step::FadeIn;
    }
    if (TransitionStep==Step::FadeIn || (TransitionStep==Step::Restoring && Era->GetStage()!=Stage::Open))
    {
        if (!HasTownControlBindings() || !CombatWorld->IsCombatReady()) return;
        const auto Receipt=Era->PollEnvironmentReady(SkipToken,SkipGeneration-1,*WorldNavigation);
        if (!Receipt) return;
        if (Presentation->IsCovered(SkipToken,SkipGeneration))
            Presentation->BeginReveal(SkipToken,SkipGeneration);
        if (!Presentation->IsRevealed(SkipToken,SkipGeneration)) return;
        if (TransitionStep==Step::FadeIn &&
            !Adapter->ReportSkipReady(this,BindingRun,SkipToken,Ready::TransitionFinished)) return;
        if (TransitionStep!=Step::Restoring || !Era->OpenRevisit(*Receipt,*WorldNavigation)) return;
    }
    // Opening consumes the receipt. A delayed control acknowledgement must
    // not poll the retired Standby lease or open the environment twice.
    if (TransitionStep==Step::Restoring && Era->GetStage()==Stage::Open &&
        HasTownControlBindings() && CombatWorld->IsCombatReady() &&
        Adapter->ReportControlRestored(this,BindingRun,SkipToken))
    {
        if (BindTownDialogue()) TransitionStep=Step::Complete;
    }
}
