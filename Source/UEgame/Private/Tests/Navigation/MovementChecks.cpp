#include "Tests/Navigation/MovementProbeCharacter.h"
#include "World/Movement/SphericalCharacterMovementComponent.h"

AMovementProbeCharacter::AMovementProbeCharacter(const FObjectInitializer& Initializer)
    : Super(Initializer.SetDefaultSubobjectClass<USphericalCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    GetCharacterMovement()->bRunPhysicsWithNoController = true;
    bUseControllerRotationYaw = false;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "experiment/Session/ExperimentSession.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRadialMovementCheck, "UEgame.B04.World.RadialMovement",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
class FDriveRadialCharacter final : public IAutomationLatentCommand
{
public:
    FDriveRadialCharacter(FAutomationTestBase& InTest, ASphericalWorldRoot& InRoot, AMovementProbeCharacter& InPawn,
        FSphericalMotionKey InKey, FVector InHeading)
        : Test(InTest), Root(&InRoot), Pawn(&InPawn), Key(InKey), Heading(InHeading),
          Deadline(FPlatformTime::Seconds() + 35.) {}
    ~FDriveRadialCharacter()
    {
        if (Pawn.IsValid()) Pawn->Destroy();
        if (Root.IsValid()) Root->Destroy();
    }
    bool Update() override
    {
        if (!Pawn.IsValid() || !Root.IsValid() || !Root->GetResolvedFrame() || FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Lost character/world or timed out during radial movement phase %d"), int32(Phase)));
            return true;
        }
        auto* Move = CastChecked<USphericalCharacterMovementComponent>(Pawn->GetCharacterMovement());
        const FVector Center = FSphericalDataMapper::Centimeters(Root->GetResolvedFrame()->centerMeters);
        const FVector Position = Pawn->GetActorLocation();
        const FVector Up = (Position - Center).GetSafeNormal();
        const double Now = Pawn->GetWorld()->GetTimeSeconds();
        if (Phase == EPhase::Landing)
        {
            if (!Move->IsMotionGrounded()) return false;
            Test.TestTrue(TEXT("A rotated authored cap supports the capsule on its real collision"),
                Move->CurrentFloor.HitResult.GetComponent() == Root->GetSurface() && Up.Z < .8);
            Test.TestTrue(TEXT("Capsule up and gravity follow the radial at rest"),
                Pawn->GetActorUpVector().Equals(Up, .003) && Move->GetGravityDirection().Equals(-Up, .003));
            const double Clearance = FVector::DotProduct(Position - Move->CurrentFloor.HitResult.ImpactPoint, Up);
            const float HalfHeight = Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            Test.TestTrue(TEXT("Actual floor impact supports the capsule at its radial foot"),
                Clearance >= HalfHeight - 2. && Clearance <= HalfHeight + 4.);
            Test.AddInfo(FString::Printf(TEXT("Capsule radius=%.1f half-height=%.1f support=%.2f cm, slope=%.2f deg, step=%.1f cm"),
                Pawn->GetCapsuleComponent()->GetScaledCapsuleRadius(), HalfHeight, Clearance,
                Move->GetWalkableFloorAngle(), Move->MaxStepHeight));
            BeginGait(*Move, Now);
            Phase = EPhase::Moving;
        }
        if (Phase == EPhase::Moving)
        {
            if (!Test.TestTrue(TEXT("Grounded movement admitted current agent input"), Move->SubmitAgentMove(Key, Heading))) return true;
            if (Now - Since < .85) return false;
            const auto Speed = Move->Velocity.Length();
            const FSphericalLocomotionProfile Profile;
            const double Targets[] = {Profile.WalkSpeed, Profile.JogSpeed, Profile.RunSpeed};
            Test.TestTrue(FString::Printf(TEXT("Gait %d actually travels at its configured speed (%.1f cm/s)"), Gait, Speed),
                FMath::Abs(Speed - Targets[Gait]) < .12 * Targets[Gait]);
            Test.AddInfo(FString::Printf(TEXT("Gait %d actual speed %.2f cm/s, displacement %.2f cm, world elevation change %.2f cm"),
                Gait, Speed, FVector::Dist(Position, Start), Position.Z - Start.Z));
            Test.TestTrue(TEXT("Real capsule gained both tangent distance and world elevation"),
                FVector::Dist(Position, Start) > .45 * Move->MaxWalkSpeed && FMath::Abs(Position.Z-Start.Z) > 25.);
            Test.TestTrue(TEXT("The moving capsule and velocity follow the tilted surface"),
                Pawn->GetActorUpVector().Equals(Up, .006) && FMath::Abs(FVector::DotProduct(Move->Velocity, Up)) < 12.);
            if (++Gait < 3) { BeginGait(*Move, Now); return false; }
            ActiveCut = {Key.Run, Key.RecoveryGeneration, 9, 10, 0, Now};
            experiment::checkpoint::FreezeProof Proof;
            if (!Test.TestTrue(TEXT("Freeze a capsule while it has actual running velocity"),
                Root->GetCheckpointParticipant().FreezeForCapture(ActiveCut, Proof) == experiment::checkpoint::StepResult::Done))
                return true;
            Test.TestFalse(TEXT("Frozen space rejects additional agent steering"), Move->SubmitAgentMove(Key, Heading));
            Pawn->AddMovementInput(Heading, 1.f, true);
            Test.TestTrue(TEXT("Frozen space also rejects the normal pawn input entry"), Move->GetPendingInputVector().IsNearlyZero());
            Start = Position;
            FrozenVelocity = Move->Velocity;
            Since = Now;
            Phase = EPhase::Frozen;
            return false;
        }
        if (Phase == EPhase::Frozen)
        {
            if (Now - Since < .3) return false;
            Test.TestTrue(TEXT("A capture preserves binding and velocity without integrating across game frames"),
                Move->GetMotionKey() == Key && Move->Velocity == FrozenVelocity && Position.Equals(Start, .01));
            Root->GetCheckpointParticipant().ReleaseFreeze(ActiveCut);
            Test.TestTrue(TEXT("Releasing a normal cut admits the same actor key"), Move->SubmitAgentMove(Key, Heading));
            Phase = EPhase::Resumed;
            return false;
        }
        if (Phase == EPhase::Resumed)
        {
            if (FVector::Dist(Position, Start) < 10.) return false;
            const FVector Before = Move->Velocity;
            Move->CancelAgentMove(Key);
            Test.TestTrue(TEXT("Canceling steering preserves physical velocity"), Move->Velocity == Before);
            Move->SetAutonomousMovementAllowed(Key, false);
            Test.TestFalse(TEXT("Attack or stun suppresses autonomous input"), Move->SubmitAgentMove(Key, Heading));
            Since = Now;
            Phase = EPhase::Braking;
        }
        if (Phase == EPhase::Braking)
        {
            if (Now - Since < .8) return false;
            Test.TestTrue(TEXT("CharacterMovement brakes after steering is withdrawn"), Move->Velocity.Length() < 10.);
            Move->SetAutonomousMovementAllowed(Key, true);
            Start = Position;
            ActiveCut = {Key.Run, Key.RecoveryGeneration, 11, 12, 0, Now};
            experiment::checkpoint::FreezeProof Proof;
            Pawn->AddMovementInput(Heading, 1.f, true);
            if (!Test.TestTrue(TEXT("A capture can close and reopen between movement ticks"),
                !Move->GetPendingInputVector().IsNearlyZero() && Move->SubmitAgentMove(Key, Heading) &&
                Root->GetCheckpointParticipant().FreezeForCapture(ActiveCut, Proof) ==
                    experiment::checkpoint::StepResult::Done)) return true;
            Root->GetCheckpointParticipant().ReleaseFreeze(ActiveCut);
            Since = Now;
            Phase = EPhase::BriefCut;
            return false;
        }
        if (Phase == EPhase::BriefCut)
        {
            if (!Test.TestTrue(TEXT("A sub-frame capture invalidated the buffered autonomous input"),
                Move->Velocity.Length() < 1. && FVector::VectorPlaneProject(Position-Start, Up).Length() < .05)) return true;
            if (Now - Since < .15) return false;
            Pawn->LaunchCharacter(Up * 550., true, true);
            Phase = EPhase::Launch;
            return false;
        }
        if (Phase == EPhase::Launch)
        {
            if (!Move->IsFalling() || FVector::DotProduct(Position - Start, Up) < 25.) return false;
            const auto PhysicalVelocity = Move->Velocity;
            Test.TestFalse(TEXT("Airborne launch rejects steering"), Move->SubmitAgentMove(Key, Heading));
            Move->CancelAgentMove(Key);
            Test.TestTrue(TEXT("Cancel preserves real radial knockback during flight"), PhysicalVelocity == Move->Velocity &&
                FVector::DotProduct(PhysicalVelocity, Up) > 0.);
            Phase = EPhase::Relanding;
            return false;
        }
        return UpdateRecovery(*Move, Now, Position, Up);
    }
private:
    enum class EPhase { Landing, Moving, Frozen, Resumed, Braking, BriefCut, Launch, Relanding, AwaitActivation, Restored, DirectInput };
    bool UpdateRecovery(USphericalCharacterMovementComponent& Movement, double Now, FVector Position, FVector Up)
    {
        auto* Move = &Movement;
        auto Restored = Key;
        ++Restored.RecoveryGeneration;
        if (Phase == EPhase::AwaitActivation)
        {
            if (Now - Since < .3) return false;
            Test.TestTrue(TEXT("Rebuilt but unactivated physics stays at the installation position"),
                Move->IsFalling() && Position.Equals(Start, .01) && Move->GetMotionKey() == Restored &&
                !Root->CanDriveMovement(Key.Run, Restored.RecoveryGeneration));
            experiment::ExperimentSession Session(Key.Run);
            const auto Capture = Session.CaptureCheckpoint({Key.Run, 0, 1});
            if (!Capture) { Test.AddError(TEXT("Initial Session could not supply the checkpoint")); return true; }
            const experiment::SessionRestoreKey Target{Capture->source, Restored.RecoveryGeneration, 3};
            if (!Test.TestTrue(TEXT("Session installed and activated the matching recovered continuation"),
                Session.CommitCheckpointRestore(*Capture, Target) && Session.ActivateRecoveredCheckpoint(Target).accepted)) return true;
            const auto View = Session.View();
            Root->SetMotionAdmission([Run = View.runId, Generation = View.recoveryGeneration](uint64 InRun, uint64 InGeneration)
                { return Run == InRun && Generation == InGeneration; });
            Test.TestTrue(TEXT("The admitted Session reopens only its matching physics"),
                Root->CanDriveMovement(Key.Run, Restored.RecoveryGeneration) && !Root->CanDriveMovement(Key.Run, Key.RecoveryGeneration));
            Since = Now;
            Phase = EPhase::Restored;
            return false;
        }
        if (Phase == EPhase::Restored)
        {
            if (Now - Since < .4 || !Move->IsMotionGrounded()) return false;
            Test.TestTrue(TEXT("Steering queued before recovery never moves the newly bound capsule"),
                FVector::VectorPlaneProject(Position - Start, Up).Length() < 1.);
            Since = Now;
            Phase = EPhase::DirectInput;
        }
        if (Phase == EPhase::DirectInput)
        {
            Pawn->AddMovementInput(Heading, 1.f, true);
            if (Now - Since < .3) return false;
            Test.TestTrue(TEXT("The real pawn input entry drives the newly admitted movement component"),
                FVector::VectorPlaneProject(Position - Start, Up).Length() > 10.);
            Move->ResetMotionContext();
            auto* LaggingRoot = Pawn->GetWorld()->SpawnActor<ASphericalWorldRoot>(Root->GetActorLocation() + FVector(100000,0,0), Root->GetActorRotation());
            if (!LaggingRoot) { Test.AddError(TEXT("Could not create retained old root")); return true; }
            auto* Config = LoadObject<USphericalWorldConfig>(nullptr, *Root->GetBoundConfigPath());
            LaggingRoot->BindCheckpointRun(Key.Run, Key.RecoveryGeneration);
            Test.TestTrue(TEXT("A live earlier-generation root cannot reclaim the reused actor"),
                LaggingRoot->InitializeSpatial(Config) && !Move->BindMotionContext(Key, *LaggingRoot));
            LaggingRoot->Destroy();
            Test.TestFalse(TEXT("A retired entity binding cannot reclaim an empty movement component"),
                Move->BindMotionContext(Restored, *Root.Get()));
            auto New = Restored;
            ++New.BindingRevision;
            Test.TestTrue(TEXT("Rebind replacement actor generation"), Move->BindMotionContext(New, *Root.Get()));
            Test.TestFalse(TEXT("Old actor generation cannot submit steering"), Move->SubmitAgentMove(Restored, Heading));
            Test.TestFalse(TEXT("Old actor generation cannot alter current gait"), Move->SetLocomotionGait(Restored, ESphericalGait::Walk));
            Root->Destroy();
            Test.TestTrue(TEXT("Destroyed spatial owner invalidates the movement binding"), Move->GetMotionKey() == FSphericalMotionKey{});
            return true;
        }
        if (!Move->IsMotionGrounded()) return false;
        Test.TestTrue(TEXT("Returned to the same physical cap under gravity"), Move->CurrentFloor.HitResult.GetComponent() == Root->GetSurface());
        using namespace experiment::checkpoint;
        auto& Space = Root->GetCheckpointParticipant();
        const CaptureBarrier Cut{Key.Run, Key.RecoveryGeneration, 1, 2, 0, Now};
        const auto Version = Space.GetVersion();
        const CheckpointManifest Manifest{Cut, Key.SpatialRevision, {&Version,1}, {}};
        FreezeProof Proof;
        if (!Test.TestTrue(TEXT("Capture the live spatial authority before reusing the actor"),
                Space.FreezeForCapture(Cut, Proof) == StepResult::Done)) return true;
        const auto Value = Space.CaptureCheckpointValue(Manifest, Proof);
        Space.ReleaseFreeze(Cut);
        if (!Test.TestTrue(TEXT("Queue old steering on the supported capsule before restore"), Value.has_value() &&
                Move->SubmitAgentMove(Key, Heading))) return true;
        const RestoreKey Recovery{Key.Run, Cut.captureId, 3, Key.RecoveryGeneration + 1, 4};
        if (!Test.TestTrue(TEXT("Real same-root cancellation withdraws the old chart"),
                Space.CancelAndDrain(Recovery) == StepResult::Done && Move->GetMotionKey() == FSphericalMotionKey{}))
            return true;
        Test.TestFalse(TEXT("A replacement cannot bind a partly rebuilt space"), Move->BindMotionContext(Restored, *Root.Get()));
        if (!Test.TestTrue(TEXT("Real restore and rebuild qualify only the new generation on the same root"),
                Space.RestoreCheckpointValue(*Value, Manifest, Recovery) == StepResult::Done &&
                Space.RebuildBindings(Recovery) == StepResult::Done && Move->BindMotionContext(Restored, *Root.Get())))
            return true;
        Test.TestFalse(TEXT("Prior recovery cannot rebind the reused instance"), Move->BindMotionContext(Key, *Root.Get()));
        Test.TestFalse(TEXT("Prior recovery cannot submit steering"), Move->SubmitAgentMove(Key, Heading));
        Phase = EPhase::AwaitActivation;
        Since = Now;
        Start = Position;
        return false;
    }
    void BeginGait(USphericalCharacterMovementComponent& Move, double Now)
    {
        static constexpr ESphericalGait Gaits[]{ESphericalGait::Walk, ESphericalGait::Jog, ESphericalGait::Run};
        Test.TestTrue(TEXT("Selected bound gait"), Move.SetLocomotionGait(Key, Gaits[Gait]));
        Start = Pawn->GetActorLocation();
        Since = Now;
    }
    FAutomationTestBase& Test;
    TWeakObjectPtr<ASphericalWorldRoot> Root;
    TWeakObjectPtr<AMovementProbeCharacter> Pawn;
    FSphericalMotionKey Key;
    FVector Heading, Start = FVector::ZeroVector;
    FVector FrozenVelocity = FVector::ZeroVector;
    experiment::checkpoint::CaptureBarrier ActiveCut{};
    double Deadline, Since = 0.;
    int32 Gait = 0;
    EPhase Phase = EPhase::Landing;
};
}

bool FRadialMovementCheck::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) { World = Context.World(); break; }
    if (!TestNotNull(TEXT("Requires a real game world"), World)) return false;
    auto* Config = LoadObject<USphericalWorldConfig>(nullptr, TEXT("/Game/UEgame/World/Spherical/DA_SphericalWorld.DA_SphericalWorld"));
    if (!TestNotNull(TEXT("Authored B03 spatial configuration"), Config)) return false;
    const FTransform Transform(FRotator(58, 17, 0), FVector(210000, 180000, 150000));
    auto* Root = World->SpawnActor<ASphericalWorldRoot>(Transform.GetLocation(), Transform.Rotator());
    if (!TestNotNull(TEXT("Spawn isolated test cap"), Root)) return false;
    if (!Root->InitializeSpatial(Config)) { Root->Destroy(); AddError(TEXT("Could not initialize authored space")); return false; }
    Root->BindCheckpointRun(7, 0);
    const auto* Frame = Root->GetResolvedFrame();
    const FVector Center = FSphericalDataMapper::Centimeters(Frame->centerMeters);
    const FVector Up = FSphericalDataMapper::ToVector(Frame->up);
    const FVector Start = Center + Up * (Frame->radiusMeters * 100. + 145.);
    auto* Pawn = World->SpawnActor<AMovementProbeCharacter>(Start, FRotator::ZeroRotator);
    if (!Pawn) { Root->Destroy(); AddError(TEXT("Could not spawn character")); return false; }
    auto* Move = Cast<USphericalCharacterMovementComponent>(Pawn->GetCharacterMovement());
    const FSphericalMotionKey Key{7, 19, 1, Root->GetSpatialRevision()};
    if (!TestTrue(TEXT("The character's unique movement component bound its actual capsule"), Move &&
        Move->UpdatedComponent == Pawn->GetCapsuleComponent() && Move->BindMotionContext(Key, *Root)))
    {
        Pawn->Destroy(); Root->Destroy(); return false;
    }
    TestFalse(TEXT("Spawned above the cap cannot accept a path before actual landing"), Move->SubmitAgentMove(Key, Up));
    ADD_LATENT_AUTOMATION_COMMAND(FDriveRadialCharacter(*this, *Root, *Pawn, Key, FSphericalDataMapper::ToVector(Frame->east)));
    return true;
}
#endif
