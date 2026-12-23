#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Audio/AudioCheckpointParticipant.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Audio/RevisitVoiceComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Persistence/ExperimentCheckpointConfig.h"
#include "Persistence/ExperimentLogWriter.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "Revisit/RevisitConfig.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "Revisit/RevisitCheckpointParticipant.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/PlayerCheckpointParticipant.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatConfig.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "Environment/EnvironmentTransitionComponent.h"
#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeCheckpointParticipant.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentCheckpointParticipant.h"
#include "Environment/EnvironmentPresentationComponent.h"
#include "GameFramework/PlayerController.h"

experiment::RunId UExperimentSubsystem::BindPersistentWorld(AExperimentWorldDirector* Director,
    const FString& ExperimentRoot, uint64 ResumeRun)
{
    check(IsInGameThread());
    if (!CanBindWorld(Director) || ExperimentRoot.IsEmpty()) return 0;
    auto* Snapshot = Director->GetSnapshotComponent();
    if (!CheckpointConfig)
        CheckpointConfig = LoadObject<UExperimentCheckpointConfig>(nullptr,
            TEXT("/Game/UEgame/Persistence/DA_ExperimentCheckpoint.DA_ExperimentCheckpoint"));
    if (!CheckpointConfig || !CheckpointConfig->ValidateConfig()) return 0;
    auto* NewRecovery = NewObject<UExperimentRecoveryCoordinator>(this);
    uint64 Run{};
    if (!NewRecovery->OpenWorld(this, Director, Snapshot, CheckpointConfig,
        NewObject<UExperimentLogWriter>(this), ExperimentRoot, ResumeRun, Run)) return 0;

    Recovery = NewRecovery;
    FinishWorldBinding(Director, Run);
    const TWeakObjectPtr<ASphericalWorldRoot> Root(Director->GetSpatialRoot());
    if (Root.IsValid())
    {
        const TWeakObjectPtr<UExperimentRecoveryCoordinator> Owner(NewRecovery);
        const TWeakObjectPtr<UExperimentSubsystem> Host(this);
        Root->SetMotionAdmission([Host, Owner, Run](uint64 RequestedRun, uint64 Generation) {
            if (!Host.IsValid() || !Owner.IsValid() || Host->Recovery != Owner.Get() ||
                RequestedRun != Run || !Owner->AllowsGameplay()) return false;
            const auto Current = Host->View();
            return Current.IsSet() && Current->runId == Run && Current->recoveryGeneration == Generation &&
                Current->phase!=experiment::ExperimentPhase::TimeSkip && Current->phase!=experiment::ExperimentPhase::Ended;
        });
    }
    using namespace experiment::checkpoint;
    TWeakObjectPtr<USphericalNavigationComponent> Navigation;
    TWeakObjectPtr<AExperimentCharacter> Player;
    TWeakObjectPtr<UEncounterBehaviorComponent> Encounter;
    TWeakObjectPtr<UExperimentCombatWorldComponent> Combat;
    TWeakObjectPtr<UTreeWorldComponent> Forest;
    TWeakObjectPtr<UEnvironmentWorldComponent> Environment;
    TWeakObjectPtr<URevisitNarrativeComponent> Revisit;
    if (!Recovery->CanRestoreTerminalWithoutWorld() && (!Root.IsValid() || !Snapshot->RegisterParticipant<FSphericalCheckpointValue>(Domain::Spherical, *Root.Get(),
        Root->GetCheckpointParticipant(), &FSphericalCheckpointValue::Encode, &FSphericalCheckpointValue::Decode)))
    {
        UnbindWorld(Director);
        return 0;
    }
    if (!Recovery->CanRestoreTerminalWithoutWorld())
    {
        if (Director->UsesPlayerPawn())
        {
            Navigation = Director->GetWorldNavigation();
            bool bDraft = false;
#if WITH_DEV_AUTOMATION_TESTS
            FString TestRun;
            FGuid TestId;
            bDraft = FParse::Param(FCommandLine::Get(),TEXT("ExperimentRevisitDraft")) &&
                FParse::Value(FCommandLine::Get(),TEXT("ExperimentTestRun="),TestRun) &&
                FGuid::ParseExact(TestRun,EGuidFormats::Digits,TestId) && TestId.IsValid();
#endif
            // Import on an owned instance. A draft run must never populate the shared asset.
            auto* Source = Director->RevisitConfig.LoadSynchronous();
            auto* Content = Source ? DuplicateObject<URevisitConfig>(Source,Director) : nullptr;
            Director->RevisitContent = Content && Content->ImportSource(bDraft) ? Content : nullptr;
            if (Director->RevisitContent)
            {
                Revisit = Director->GetNarrative();
                auto& Participant = Revisit->GetCheckpointParticipant();
                if (!Participant.Configure(Run,Session->RecoveryGeneration(),*Root.Get(),*Content,
                        *Director->GetRevisitLayout(),*Director->GetPresentation()) ||
                    !Snapshot->RegisterParticipant<FRevisitCheckpointValue>(Domain::Revisit,*Revisit.Get(),Participant,
                        &FRevisitCheckpointValue::Encode,&FRevisitCheckpointValue::Decode,
                        [Revisit](const CaptureBarrier& Barrier)
                        {
                            if (Revisit.IsValid()) Revisit->GetCheckpointParticipant().AbandonFreeze(Barrier);
                        }))
                {
                    UnbindWorld(Director);
                    return 0;
                }
            }
            auto* Controller = Director->GetWorld()->GetFirstPlayerController();
            if (Controller && Controller->IsLocalController())
                Player = Cast<AExperimentCharacter>(Controller->GetPawn());
            if (!Player.IsValid() || Player->GetController() != Controller ||
                !Navigation.IsValid() || !Director->PrepareWorldNavigation(Run, Session->RecoveryGeneration()) ||
                !Snapshot->RegisterParticipant<FSphericalNavCheckpointValue>(Domain::Navigation, *Navigation.Get(),
                    Navigation->GetCheckpointParticipant(), &FSphericalNavCheckpointValue::Encode, &FSphericalNavCheckpointValue::Decode) ||
                !Snapshot->RegisterParticipant<FPlayerCheckpointValue>(Domain::Player, *Player.Get(),
                    Player->GetCheckpointParticipant(), &FPlayerCheckpointValue::Encode, &FPlayerCheckpointValue::Decode))
            {
                UnbindWorld(Director);
                return 0;
            }
            if (Director->UsesEncounter())
            {
                Encounter=Director->GetEncounter();
                Combat=Director->GetCombatWorld();
                Forest=Director->GetForest();
                Environment=Director->GetEnvironment();
                auto* CombatData=Director->CombatConfig.LoadSynchronous();
                auto* TreeData=Director->TreeConfig.LoadSynchronous();
                if (!Encounter.IsValid() || !Combat.IsValid() ||
                    !Forest.IsValid() || !Environment.IsValid() ||
                    !CombatData || !TreeData || !Combat->GetCheckpointParticipant().ConfigureRun(
                        Run,Root->GetSpatialRevision(),*CombatData,Root.Get(),TreeData->CutLimitCm) ||
                    !Snapshot->RegisterParticipant<FTreeCheckpointValue>(Domain::Trees,*Forest.Get(),
                        Forest->GetCheckpointParticipant(),&FTreeCheckpointValue::Encode,&FTreeCheckpointValue::Decode) ||
                    !Snapshot->RegisterParticipant<FEnvironmentCheckpointValue>(Domain::Environment,*Environment.Get(),
                        Environment->GetCheckpointParticipant(),&FEnvironmentCheckpointValue::Encode,&FEnvironmentCheckpointValue::Decode) ||
                    !Snapshot->RegisterParticipant<FGoblinCheckpointValue>(Domain::Encounter,*Encounter.Get(),
                        Encounter->GetCheckpointParticipant(),&FGoblinCheckpointValue::Encode,&FGoblinCheckpointValue::Decode) ||
                    !Snapshot->RegisterParticipant<FCombatCheckpointValue>(Domain::Combat,*Combat.Get(),
                        Combat->GetCheckpointParticipant(),&FCombatCheckpointValue::Encode,&FCombatCheckpointValue::Decode))
                {
                    UnbindWorld(Director);
                    return 0;
                }
            }
            if (Revisit.IsValid() || Forest.IsValid())
            {
                TWeakObjectPtr<URevisitLayoutComponent> Layout(Director->GetRevisitLayout());
                Navigation->GetCheckpointParticipant().SetGeometryResolver(
                    [Layout,Forest](const experiment::material::GeometryKey& Key,FSphericalObstacleUpdate& Out)
                    {
                        if (Forest.IsValid() && Forest->ResolveObstacle(Key,Out)) return StepResult::Done;
                        TArray<FSphericalObstacleUpdate> Obstacles;
                        if (!Layout.IsValid() || !Layout->AppendObstacles(Obstacles)) return StepResult::Fault;
                        for (const auto& Live : Obstacles)
                            if (Live.Entity==Key.entity && Live.Generation==Key.generation &&
                                Live.GeometryRevision==Key.geometryRevision && Live.PoseRevision==Key.poseRevision)
                            {
                                Out=Live;
                                return StepResult::Done;
                            }
                        return StepResult::Fault;
                    });
            }
        }
        AudioCheckpoint = MakeShared<FAudioCheckpointParticipant>(*Director->GetWorldAudio(), *Director->GetVoiceComponent());
        AudioCheckpoint->BindForRun(Director->AudioConfig.LoadSynchronous());
        if (!Snapshot->RegisterParticipant<FAudioCheckpointValue>(Domain::Audio, *Director->GetWorldAudio(),
            *AudioCheckpoint, &FAudioCheckpointValue::Encode, &FAudioCheckpointValue::Decode,
            [Audio = AudioCheckpoint](const CaptureBarrier& Barrier) { Audio->AbandonFreeze(Barrier); }))
        {
            UnbindWorld(Director);
            return 0;
        }
    }
    const bool bRequiresPlayer = Director->UsesPlayerPawn();
    const TWeakObjectPtr<UExperimentAudioWorldComponent> Mix(Director->GetWorldAudio());
    const TWeakObjectPtr<URevisitLayoutComponent> TownLayout(Director->GetRevisitLayout());
    Snapshot->SetInventoryResolver([Root, Navigation, Player, Revisit, bRequiresPlayer, Audio = AudioCheckpoint,
        Encounter,Combat,Forest,Environment,Mix,TownLayout,bRequiresEncounter=Director->UsesEncounter()]
        (experiment::ExperimentPhase Phase, const FCheckpointEnvelope* Saved, FCheckpointWorldInventory& Out)
    {
        if (!Root.IsValid() || !Root->GetResolvedFrame() || !Audio) return false;
        Out.SpatialRevision = Root->GetSpatialRevision();
        Out.Domains.Add(Root->GetCheckpointParticipant().GetVersion());
        if (bRequiresPlayer)
        {
            if (!Navigation.IsValid() || !Player.IsValid() || !Player->IsLocallyControlled() ||
                !Player->GetController() || Player->GetController()->GetPawn() != Player.Get()) return false;
            if (Revisit.IsValid())
            {
                if (!Revisit->GetCheckpointParticipant().AppendInventory(Phase,Saved,Out)) return false;
            }
            else if (Phase==experiment::ExperimentPhase::Revisit) return false;
            // Restore shapes and fuel before navigation asks for live obstacle geometry.
            if (bRequiresEncounter && (!Forest.IsValid() || !Environment.IsValid() ||
                !Forest->GetCheckpointParticipant().AppendInventory(Phase,Saved,Out) ||
                !Environment->GetCheckpointParticipant().AppendInventory(Phase,Saved,Out))) return false;
            Out.Domains.Add(Navigation->GetCheckpointParticipant().GetVersion());
            Out.Domains.Add(Player->GetCheckpointParticipant().GetVersion());
            Out.Entities.Add(FPlayerCheckpointParticipant::GetEntityVersion());
            // Rebuild player and NPC poses before combat records its sweep origins.
            if (bRequiresEncounter)
            {
                using EPhase=experiment::ExperimentPhase;
                const auto* Runtime=&Environment->ReadEnvironment();
                std::optional<FEnvironmentCheckpointValue> Source;
                if (Saved)
                {
                    const auto Find=[Saved](Domain Owner)
                    {
                        return Saved->Domains.FindByPredicate([Owner](const auto& D){return D.Version.domain==Owner;});
                    };
                    const auto* Region=Find(Domain::Environment);
                    const auto* Sound=Find(Domain::Audio);
                    if (!Region || !Sound) return false;
                    Source=FEnvironmentCheckpointValue::Decode(Region->Data);
                    const auto Value=FAudioCheckpointValue::Decode(Sound->Data);
                    if (!Source || !Value || Value->Epoch!=Source->Runtime.Lease.Epoch) return false;
                    Runtime=&Source->Runtime;
                    if (Runtime->Lease.Epoch==2)
                    {
                        const auto* Part=Find(Domain::Revisit);
                        if (!Part) return false;
                        const auto Scene=FRevisitCheckpointValue::Decode(Part->Data);
                        if (!Scene || Scene->Layout.ChildStory!=2 || Scene->Layout.TeacherEntity!=531 ||
                            Scene->Layout.CrowdEntity!=532 || Scene->Layout.Run!=Runtime->Lease.Run ||
                            Scene->Layout.Epoch!=Runtime->Lease.Epoch || Scene->Layout.Token!=Runtime->Token ||
                            Scene->Layout.Recovery!=Runtime->Lease.Recovery ||
                            Scene->Layout.Revision!=Runtime->LayoutRevision) return false;
                    }
                }
                else
                {
                    const auto& Lease=Runtime->Lease;
                    if (!Mix.IsValid() || Mix->GetCheckpointBinding()!=FWorldAudioBinding{Lease.Run,Lease.Epoch,Lease.Recovery})
                        return false;
                    if (Lease.Epoch==2)
                    {
                        const auto* Scene=TownLayout.IsValid() ? TownLayout->CapturePreparedLayout() : nullptr;
                        if (!Scene || Scene->Job.Token!=Runtime->Token || Scene->Job.Epoch!=Lease.Epoch ||
                            Scene->Job.Run!=Lease.Run || Scene->Job.Recovery!=Lease.Recovery ||
                            Scene->Job.Revision!=Runtime->LayoutRevision) return false;
                    }
                }
                const bool bOldCast=Phase==EPhase::Preparing || Phase==EPhase::Rescue ||
                    (Phase==EPhase::TimeSkip && Runtime->Lease.Epoch==1 && Runtime->Mode!=EEnvironmentMode::Sealed);
                if (bOldCast && (!Encounter.IsValid() ||
                    !Encounter->GetCheckpointParticipant().AppendInventory(Phase,Saved,Out))) return false;
                if ((bOldCast || Phase==EPhase::Revisit) && (!Combat.IsValid() ||
                    !Combat->GetCheckpointParticipant().AppendInventory(Saved,Out))) return false;
            }
        }
        Out.Domains.Add(Audio->GetVersion());
        return true;
    });
    Recovery->ActivateVerifiedCut = [this, Director](experiment::SessionRestoreKey Key, experiment::ExperimentMoment)
    {
        if (Director->UsesEncounter())
        {
            Director->Era->CancelJob();
            Director->SkipToken=0;
            Director->TransitionStep=AExperimentWorldDirector::ETransitionStep::Idle;
            Director->GetPresentation()->CancelPresentation();
            Director->Weather->ClearEffects();
            if (!Director->UpdateLandscape()) return false;
        }
        if (auto* Content=Director->GetRevisitContent())
        {
            auto* Layout=Director->GetRevisitLayout();
            const auto Current=View();
            if (!Current || !Director->GetSpatialRoot()) return false;
            const auto* Scene=Layout->CapturePreparedLayout();
            const bool bNoRestoredTown=Current->phase==experiment::ExperimentPhase::TimeSkip &&
                (!Scene || Scene->Job.Recovery!=Key.generation);
            if (Current->phase==experiment::ExperimentPhase::Rescue ||
                Current->phase==experiment::ExperimentPhase::Preparing || bNoRestoredTown)
            {
                Director->GetNarrative()->ResetNarrative();
                Layout->ResetLayout();
            }
            if (!Director->GetNarrative()->GetCheckpointParticipant().Configure(Key.source.run,Key.generation,
                    *Director->GetSpatialRoot(),*Content,*Layout,*Director->GetPresentation())) return false;
        }
        auto Effects = ActivateInstalledCheckpoint(Director, Key);
        if (!Effects.accepted) return false;
        if (Director->UsesEncounter() && View()->phase==experiment::ExperimentPhase::Revisit)
        {
            if (!Director->BindTownDialogue()) return false;
            Director->TransitionStep=AExperimentWorldDirector::ETransitionStep::Complete;
        }
        for (const auto& Effect : Effects.commands)
            if (!DispatchWorldEffect(Director, Effect)) return false;
        return true;
    };
    Recovery->EndAffectedRun = [this, Director, Run]()
    {
        const auto Now = SampleBranchClock();
        return Now && IsCurrentBinding(Director, Run) && Session->EndForTechnicalFault(*Now);
    };
    Recovery->ResumeNormalWorldClock = [this, Director, Run](double WorldAtCut)
    {
        const auto Now = SampleBranchClock();
        if (!Now || !IsCurrentBinding(Director, Run)) return;
        ClockMapping = {{Director->GetWorld()->GetTimeSeconds(), FPlatformTime::Seconds()}, {WorldAtCut, Now->realSeconds}};
    };
    Recovery->BeginNextRun = [this, Director, Run]()
    {
        if (IsCurrentBinding(Director, Run))
        {
            bStartNewOnTravel = true;
            UGameplayStatics::OpenLevel(Director, FName(*UGameplayStatics::GetCurrentLevelName(Director)));
        }
    };
    return Run;
}

bool UExperimentSubsystem::AllowsGameplay() const
{
    return !Recovery || Recovery->AllowsGameplay();
}

void UExperimentSubsystem::PumpCheckpoint(AExperimentWorldDirector* Director)
{
    if (!Recovery || !Session || !IsCurrentBinding(Director, Session->View().runId)) return;
    if (Director->UsesEncounter() && !Recovery->CanRestoreTerminalWithoutWorld() &&
        Recovery->GetState()==EExperimentRecoveryState::AwaitingContinue &&
        !Director->IsBootstrapAssembled() && !Director->bLandscapeFailed)
    {
        const auto Status=Director->GetWorldNavigation()->GetBuildStatus();
        if (Status==ESphericalNavResult::PendingBuild || Status==ESphericalNavResult::Ready) return;
    }
    // A cold continuation already passed per-domain recovery checks. Its
    // restored town cannot and must not recreate the initial rescue roster.
    if (!Recovery->HasInitialBaseline() && !Recovery->GetCoverGeneration() &&
        Recovery->GetState() == EExperimentRecoveryState::Capture &&
        !Director->IsBootstrapAssembled())
    {
        if (!Director->UsesPlayerPawn()) return;
        const auto NavState = Director->GetWorldNavigation()->GetBuildStatus();
        if (!Director->bLandscapeFailed &&
            (NavState == ESphericalNavResult::PendingBuild || NavState == ESphericalNavResult::Ready)) return;
        // A failed navigation domain must reach the capture coordinator so that
        // the player can see the fault instead of waiting on preparation forever.
    }
    const auto Now = SampleBranchClock();
    if (Now) Recovery->PumpOperation(*Now, FPlatformTime::Seconds());
}

void UExperimentSubsystem::ReleaseRecovery()
{
    if (Recovery) Recovery->CancelForWorld();
    Recovery = nullptr;
    if (BoundDirector.IsValid()) BoundDirector->GetSnapshotComponent()->CancelForWorld();
    AudioCheckpoint.Reset();
}
