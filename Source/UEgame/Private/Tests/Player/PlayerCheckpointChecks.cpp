#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerRestoreCheck,"UEgame.B05.World.CheckpointRecovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
using namespace experiment::checkpoint;
using State=EExperimentRecoveryState;
class FExercisePlayerRestore final : public IAutomationLatentCommand
{
public:
    FExercisePlayerRestore(FAutomationTestBase& In,AExperimentPlayerController& PC,AExperimentWorldDirector& World)
        : Test(In),Controller(&PC),Director(&World),Deadline(FPlatformTime::Seconds()+70.) {}
    ~FExercisePlayerRestore()
    {
        if (Controller.IsValid())
        {
            Controller->InterruptPlayerInput(EPlayerInterruption::Focus);
            if (bHeld) FireKey(false);
        }
        if (bBound && Pawn.IsValid())
        {
            Pawn->SampleCombat.Unbind();
            Pawn->ConsumeAttack.Unbind();
            Pawn->ConsumeLanding.Unbind();
        }
    }

    bool Update() override
    {
        if (!Controller.IsValid() || !Director.IsValid() || FPlatformTime::Seconds()>Deadline)
            return Fail(TEXT("Lost the normal viewport or timed out"));
        auto* PC=Controller.Get();
        auto* C=Cast<AExperimentCharacter>(PC->GetPawn());
        auto* Host=PC->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* Coordinator=Host ? Host->GetRecoveryCoordinator() : nullptr;
        auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        auto* Root=Director->GetSpatialRoot();
        if (!C || !Coordinator || !Camera || !Root) return Fail(TEXT("Normal game binding is incomplete"));
        auto* Move=C->PlayerMovement();
        const auto Key=Move->GetMotionKey();
        if (Coordinator->GetState()==State::RecoveryPaused) return Fail(*Coordinator->GetLastDiagnostic());
        if (Step && Pawn.Get()!=C) return Fail(TEXT("Player possession changed during restore"));
        if (Step==0)
        {
            if (!C->CanPlay() || !PC->IsPlayerControlReady() || !Move->IsMotionGrounded() || !Camera->GetFinalAim()) return false;
            if (C->SampleCombat.IsBound() || C->ConsumeAttack.IsBound() || C->ConsumeLanding.IsBound())
                return Fail(TEXT("A live combat owner cannot be replaced by the B05 fixture"));
            Pawn=C;
            bBound=true;
            C->SampleCombat.BindLambda([](const FSphericalMotionKey&){return FPlayerCombatSnapshot{true,false,true,{}};});
            C->ConsumeAttack.BindLambda([this](const FPlayerAttackIntent&){++Attacks;return true;});
            Camera->ApplyView(*C,true);
            FireKey(true);
            Step=1;
        }
        else if (Step==1)
        {
            if (!PC->IsAiming(EPlayerAttack::Fireball) || !Camera->GetFinalAim()) return false;
            if (!C->RequestDodge()) return Fail(TEXT("Cannot start a grounded quickstep"));
            Move->StartNewPhysics(.04f,0);
            StartKey=Key;
            if (!ProbeCut(*Root,*C)) return Fail(TEXT("Player checkpoint roundtrip failed"));
            if (!Test.TestTrue(TEXT("A partial displacement and live protection were captured"),
                Saved.Mode==MOVE_Custom && Saved.DodgeSerial && Saved.RemainingCm>0 &&
                Saved.RemainingCm<C->GetPlayerConfig()->QuickstepCm && Saved.WindowEnd>Saved.LogicalSeconds &&
                !PC->IsAiming(EPlayerAttack::Fireball))) return true;
            if (!Coordinator->RequestCheckpoint()) return Fail(TEXT("Saving the quickstep was rejected"));
            Host->PumpCheckpoint(Director.Get());
            Step=2;
        }
        else if (Step==2)
        {
            if (!Coordinator->AllowsGameplay()) return false;
            Move->ClearDodge();
            Camera->ApplyView(*C,true);
            if (!Test.TestTrue(TEXT("Third person is visible on the discarded branch"),
                C->GetSilhouetteForTest() && C->GetSilhouetteForTest()->IsVisible())) return true;
            if (!Recover(*Host,*Coordinator,*Root)) return Fail(TEXT("Could not recover the saved quickstep"));
            Step=3;
        }
        else if (Step==3)
        {
            if (Coordinator->GetState()!=State::Activate) return false;
            const uint64 Generation=Coordinator->GetCoverGeneration();
            if (!Test.TestTrue(TEXT("Only the current player viewport and restored generation cover activation"),
                Generation && Generation==Key.RecoveryGeneration && Director->CanAdvanceUnderCover(Generation) &&
                !Director->CanAdvanceUnderCover(Generation+1))) return true;
            const auto Protection=Move->CaptureDodgeProtection(Key,{Saved.LogicalSeconds,Saved.LastOccurrence+1});
            if (!Test.TestTrue(TEXT("New real input and view binding, same interrupted motion and logical branch"),
                Key.Run==StartKey.Run && Key.Entity==1 && Key.RecoveryGeneration>StartKey.RecoveryGeneration &&
                Key.BindingRevision>StartKey.BindingRevision && PC->IsPlayerControlReady() && !C->CanPlay() &&
                C->GetActorLocation().Equals(Saved.Location,.05) && Move->Velocity.Equals(Saved.Velocity,.001) &&
                Move->MovementMode==MOVE_Custom && Protection.bProtected && Protection.DodgeSerial==Saved.DodgeSerial &&
                !Move->CaptureDodgeProtection(Key,{Saved.WindowEnd,Saved.LastOccurrence+2}).bProtected &&
                !Move->CaptureDodgeProtection(StartKey,{Saved.LogicalSeconds,Saved.LastOccurrence+1}).bProtected &&
                !C->SampleCombat.IsBound() && !C->ConsumeAttack.IsBound() && Camera->GetFinalAim() &&
                Camera->GetFinalAim()->Binding==Key && Camera->GetFinalAim()->WorldSeconds==Saved.LogicalSeconds &&
                Camera->GetFinalAim()->bFirstPerson==(Saved.FirstPerson!=0))) return true;
            if (!Test.TestTrue(TEXT("The restored first-person quickstep stays hidden before uncover"),
                Saved.FirstPerson && C->GetSilhouetteForTest() && !C->GetSilhouetteForTest()->IsVisible())) return true;
            C->ConsumeAttack.BindLambda([this](const FPlayerAttackIntent&){++Attacks;return true;});
            Step=4;
        }
        else if (Step==4)
        {
            if (Coordinator->AllowsGameplay() && !Test.TestTrue(TEXT("Activation retires the recovery cover"),
                !Coordinator->GetCoverGeneration() && !Director->CanAdvanceUnderCover(Key.RecoveryGeneration))) return true;
            if (!C->CanPlay()) return false;
            FireKey(false);
            if (!Test.TestTrue(TEXT("Occurrence order resumes on the restored branch"),
                C->OrderOccurrence().Order==Saved.LastOccurrence+1)) return true;
            Step=5;
        }
        else if (Step==5)
        {
            if (!Move->IsMovingOnGround() || !Move->IsMotionGrounded()) return false;
            if (!Test.TestTrue(TEXT("Quickstep completes with no spell from the old release"),
                Attacks==0 && !PC->IsAiming(EPlayerAttack::Fireball) &&
                FVector::Dist(C->GetActorLocation(),Saved.Location)>10.)) return true;
            C->ConsumeLanding.BindLambda([this](const FPlayerLanding& Hit){++Landings; LastLanding=Hit.Binding;});
            C->LaunchCharacter(-Move->GetGravityDirection()*550.,true,true);
            Step=6;
        }
        else if (Step==6)
        {
            if (!Move->IsFalling()) return false;
            if (!ProbeCut(*Root,*C) || Saved.Mode!=MOVE_Falling || !Coordinator->RequestCheckpoint())
                return Fail(TEXT("Airborne stable cut was rejected"));
            StartKey=Key;
            Host->PumpCheckpoint(Director.Get());
            Step=7;
        }
        else if (Step==7)
        {
            if (!C->CanPlay() || !Move->IsMotionGrounded()) return false;
            if (!Test.TestEqual(TEXT("Exactly one real landing in the branch to be discarded"),Landings,1)) return true;
            if (!Recover(*Host,*Coordinator,*Root)) return Fail(TEXT("Could not recover the airborne cut"));
            Step=8;
        }
        else if (Step==8)
        {
            if (Coordinator->GetState()!=State::Activate) return false;
            if (!Test.TestTrue(TEXT("Airborne restore replays neither landing nor its listener"),
                Landings==1 && !C->ConsumeLanding.IsBound() && Move->IsFalling() && Key.RecoveryGeneration>StartKey.RecoveryGeneration &&
                C->GetActorLocation().Equals(Saved.Location,.05) && Move->Velocity.Equals(Saved.Velocity,.001))) return true;
            if (!ProbeReadiness(*C,*PC)) return true;
            C->ConsumeLanding.BindLambda([this](const FPlayerLanding& Hit){++Landings; LastLanding=Hit.Binding;});
            Step=9;
        }
        else if (Step==9)
        {
            if (!C->CanPlay() || !Move->IsMotionGrounded()) return false;
            Test.TestTrue(TEXT("Only the new physical landing reaches the fresh listener exactly once"),
                Landings==2 && LastLanding==Key && Attacks==0 && PC->HasGameplayControl());
            return true;
        }
        return false;
    }

private:
    bool ProbeReadiness(AExperimentCharacter& C,AExperimentPlayerController& PC)
    {
        auto* Snapshot=Director->GetSnapshotComponent();
        if (!Test.TestTrue(TEXT("Airborne continuation is ready before late mutations"),
            Snapshot && Snapshot->VerifyRestoredCut(true))) return false;
        auto* Move=C.PlayerMovement();
        const auto& Speeds=C.GetPlayerConfig()->Locomotion;
        const auto Control=PC.GetControlRotation();
        Move->MaxWalkSpeed=Saved.MaxSpeed==Speeds.RunSpeed ? Speeds.WalkSpeed : Speeds.RunSpeed;
        const bool bSpeedRejected=!Snapshot->VerifyRestoredCut(true);
        Move->MaxWalkSpeed=Saved.MaxSpeed;
        if (!Test.TestTrue(TEXT("A different valid gait invalidates the cut until restored"),
            bSpeedRejected && Snapshot->VerifyRestoredCut(true))) return false;
        PC.SetControlRotation(Control+FRotator(0.,25.,0.));
        const bool bControlRejected=!Snapshot->VerifyRestoredCut(true);
        PC.SetControlRotation(Control);
        if (!Test.TestTrue(TEXT("Stale camera proof cannot hide a changed control rotation"),
            bControlRejected && Snapshot->VerifyRestoredCut(true))) return false;
        C.JumpCurrentCount=Saved.JumpCount ? 0 : 1;
        const bool bJumpRejected=!Snapshot->VerifyRestoredCut(true);
        C.JumpCurrentCount=Saved.JumpCount;
        if (!Test.TestTrue(TEXT("Changing the consumed jump invalidates readiness"),
            bJumpRejected && Snapshot->VerifyRestoredCut(true))) return false;

        auto* Box=NewObject<UBoxComponent>(Director.Get());
        Box->SetCanEverAffectNavigation(false);
        Box->SetBoxExtent(FVector(12.));
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->SetWorldLocation(C.GetActorLocation());
        Box->RegisterComponent();
        const bool bBlocked=Box->IsRegistered() && Box->IsPhysicsStateCreated() && !Snapshot->VerifyRestoredCut(true);
        Box->DestroyComponent();
        return Test.TestTrue(TEXT("A late blocking box invalidates airborne readiness until removed"),
            bBlocked && Snapshot->VerifyRestoredCut(true));
    }

    bool ProbeCut(ASphericalWorldRoot& Root,AExperimentCharacter& C)
    {
        auto& Space=Root.GetCheckpointParticipant();
        auto& Player=C.GetCheckpointParticipant();
        const auto Key=C.PlayerMovement()->GetMotionKey();
        const auto Now=C.SamplePlayerWorldSeconds();
        if (!Now) return false;
        const CaptureBarrier Cut{Key.Run,Key.RecoveryGeneration,610,611,0,*Now};
        const DomainVersion Versions[]{Space.GetVersion(),Player.GetVersion()};
        const EntityVersion Entity=Player.GetEntityVersion();
        const CheckpointManifest Manifest{Cut,Key.SpatialRevision,Versions,{&Entity,1}};
        FreezeProof S,P;
        if (Space.FreezeForCapture(Cut,S)!=StepResult::Done) return false;
        ON_SCOPE_EXIT { Player.ReleaseFreeze(Cut); Space.ReleaseFreeze(Cut); };
        if (Player.FreezeForCapture(Cut,P)!=StepResult::Done) return false;
        const auto Value=Player.CaptureCheckpointValue(Manifest,P);
        TArray<uint8> Bytes;
        if (!Value || !FPlayerCheckpointValue::Encode(*Value,Bytes)) return false;
        const auto Decoded=FPlayerCheckpointValue::Decode(Bytes);
        if (!Decoded || *Decoded!=*Value) return false;
        Saved=*Decoded;
        const RestoreKey Next{Key.Run,Cut.captureId,615,Key.RecoveryGeneration+1,616};
        // A newly opened world binds an empty Pawn before the first restore
        // pump. Preflight consults its config and space, not its spawn pose.
        auto* Fresh=C.GetWorld()->SpawnActor<AExperimentCharacter>(C.GetActorLocation()+C.GetActorUpVector()*500.,
            C.GetActorRotation());
        if (!Fresh) return false;
        ON_SCOPE_EXIT { Fresh->Destroy(); };
        const FSphericalMotionKey NewKey{Key.Run,1,1,Key.SpatialRevision,Key.RecoveryGeneration};
        auto& NewPlayer=Fresh->GetCheckpointParticipant();
        if (!Test.TestTrue(TEXT("A fresh Pawn needs a real initial binding but does not need the discarded pose"),
            !NewPlayer.ValidateCheckpointValue(Saved,Manifest,Next) &&
            Fresh->ResetForRun(NewKey,Root,*C.GetPlayerConfig(),[]{return false;},[]{return std::optional<double>{0.};}) &&
            NewPlayer.ValidateCheckpointValue(Saved,Manifest,Next) && !NewPlayer.CaptureReadiness(Next) &&
            !Fresh->GetActorLocation().Equals(Saved.Location,5.))) return false;
        auto Foreign=Saved;
        ++Foreign.EntityGeneration;
        auto WrongConfig=Saved;
        ++WrongConfig.ConfigRevision;
        auto Inverted=Saved;
        Inverted.Orientation=FQuat(C.GetActorForwardVector(),UE_DOUBLE_PI)*Inverted.Orientation;
        auto Changed=Saved;
        Changed.LogicalSeconds+=1;
        auto Missing=Manifest;
        Missing.entities={};
        Bytes.Add(0);
        return Test.TestTrue(TEXT("Preflight checks the real inventory, branch clock and exact payload extent"),
            Player.ValidateCheckpointValue(Saved,Manifest,Next) &&
            !NewPlayer.ValidateCheckpointValue(Foreign,Manifest,Next) &&
            !NewPlayer.ValidateCheckpointValue(WrongConfig,Manifest,Next) &&
            !NewPlayer.ValidateCheckpointValue(Inverted,Manifest,Next) &&
            !Player.ValidateCheckpointValue(Changed,Manifest,Next) && !Player.ValidateCheckpointValue(Saved,Missing,Next) &&
            !FPlayerCheckpointValue::Decode(Bytes) && !C.OrderOccurrence().Order);
    }
    bool Recover(UExperimentSubsystem& Host,UExperimentRecoveryCoordinator& Recovery,ASphericalWorldRoot& Root)
    {
        auto* Surface=Root.FindComponentByClass<UStaticMeshComponent>();
        if (!Surface || !Recovery.RequestCheckpoint()) return false;
        const auto Before=Surface->GetCollisionResponseToChannel(ECC_Pawn);
        Surface->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
        Host.PumpCheckpoint(Director.Get());
        Surface->SetCollisionResponseToChannel(ECC_Pawn,Before);
        if (Recovery.GetState()!=State::RecoveryPaused || !Recovery.RequestRecovery()) return false;
        const auto BeforeGeneration=Host.View()->recoveryGeneration;
        Host.PumpCheckpoint(Director.Get());
        const auto Cover=Recovery.GetCoverGeneration();
        // Pump twice in this frame. The preceding generation's paint cannot authorize installation.
        Host.PumpCheckpoint(Director.Get());
        return Test.TestTrue(TEXT("Without a fresh opaque paint the prior branch stays installed and closed"),
            Cover>BeforeGeneration && !Director->CanAdvanceUnderCover(Cover) &&
            Recovery.GetState()==State::Restore && !Recovery.AllowsGameplay() &&
            Host.View()->recoveryGeneration==BeforeGeneration);
    }
    void FireKey(bool bPressed)
    {
        if (!Controller.IsValid()) return;
        auto* View=Controller->GetWorld()->GetGameViewport();
        if (!View || !View->Viewport) return;
        bHeld=bPressed;
        View->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::One,bPressed?IE_Pressed:IE_Released,bPressed?1.f:0.f,
            0,FInputDeviceId::CreateFromInternalId(0),false,View->Viewport));
    }
    bool Fail(const TCHAR* Why)
    {
        Test.AddError(FString::Printf(TEXT("Player checkpoint phase %d: %s"),Step,Why));
        return true;
    }
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentPlayerController> Controller;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<AExperimentCharacter> Pawn;
    FPlayerCheckpointValue Saved;
    FSphericalMotionKey StartKey,LastLanding;
    double Deadline{};
    int32 Step{},Attacks{},Landings{};
    bool bBound{},bHeld{};
};
}

bool FPlayerRestoreCheck::RunTest(const FString&)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (Context.WorldType!=EWorldType::Game || !World) continue;
        auto* Controller=Cast<AExperimentPlayerController>(World->GetFirstPlayerController());
        if (!Controller) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World); It; ++It)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FExercisePlayerRestore(*this,*Controller,**It));
            return true;
        }
    }
    AddError(TEXT("A real local player and normal map are required"));
    return false;
}
#endif
