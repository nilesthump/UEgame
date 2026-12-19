#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Audio/AudioCheckpointParticipant.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/RevisitVoiceComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Persistence/ExperimentCheckpointConfig.h"
#include "Persistence/ExperimentLogWriter.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/PlayerCheckpointParticipant.h"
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
            return Current.IsSet() && Current->runId == Run && Current->recoveryGeneration == Generation;
        });
    }
    using namespace experiment::checkpoint;
    TWeakObjectPtr<USphericalNavigationComponent> Navigation;
    TWeakObjectPtr<AExperimentCharacter> Player;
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
    Snapshot->SetInventoryResolver([Root, Navigation, Player, bRequiresPlayer, Audio = AudioCheckpoint](experiment::ExperimentPhase, const FCheckpointEnvelope*, FCheckpointWorldInventory& Out)
    {
        if (!Root.IsValid() || !Root->GetResolvedFrame() || !Audio) return false;
        Out.SpatialRevision = Root->GetSpatialRevision();
        Out.Domains.Add(Root->GetCheckpointParticipant().GetVersion());
        if (bRequiresPlayer)
        {
            if (!Navigation.IsValid() || !Player.IsValid() || !Player->IsLocallyControlled() ||
                !Player->GetController() || Player->GetController()->GetPawn() != Player.Get()) return false;
            Out.Domains.Add(Navigation->GetCheckpointParticipant().GetVersion());
            Out.Domains.Add(Player->GetCheckpointParticipant().GetVersion());
            Out.Entities.Add(FPlayerCheckpointParticipant::GetEntityVersion());
        }
        Out.Domains.Add(Audio->GetVersion());
        return true;
    });
    Recovery->ActivateVerifiedCut = [this, Director](experiment::SessionRestoreKey Key, experiment::ExperimentMoment)
    {
        auto Effects = ActivateInstalledCheckpoint(Director, Key);
        if (!Effects.accepted) return false;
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
    if (!Recovery->HasInitialBaseline() && Recovery->GetState() == EExperimentRecoveryState::Capture &&
        !Director->IsBootstrapAssembled())
    {
        if (!Director->UsesPlayerPawn()) return;
        const auto NavState = Director->GetWorldNavigation()->GetBuildStatus();
        if (NavState == ESphericalNavResult::PendingBuild || NavState == ESphericalNavResult::Ready) return;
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
