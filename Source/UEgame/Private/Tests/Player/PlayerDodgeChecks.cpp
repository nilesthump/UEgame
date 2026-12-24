#if WITH_DEV_AUTOMATION_TESTS
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"
#include "Camera/CameraTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerDodgeCheck,"UEgame.B05.World.DodgeExecution",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
namespace
{
bool VisibleDodgeClearsRay(const USceneComponent& Body,const FMinimalViewInfo& View)
{
    if (!Body.IsVisible() || Body.GetNumChildrenComponents()==0) return false;
    const FVector Ray=View.Rotation.Vector();
    for (int32 I=0;I<Body.GetNumChildrenComponents();++I)
    {
        const auto* Part=Cast<UStaticMeshComponent>(Body.GetChildComponent(I));
        if (!Part || !Part->IsVisible()) return false;
        const auto& Bounds=Part->Bounds;
        // World-space bounding spheres must clear the live view during both
        // forward lean and inversion, independent of the local pose test.
        const FVector Offset=Bounds.Origin-View.Location;
        const double Depth=FMath::Max(0.,Offset.Dot(Ray));
        if ((Offset-Depth*Ray).SizeSquared()<=FMath::Square(Bounds.SphereRadius)) return false;
    }
    return true;
}

class FDriveDodge final : public IAutomationLatentCommand
{
public:
    FDriveDodge(FAutomationTestBase& TestIn,AExperimentCharacter& Pawn)
        : Test(TestIn), Character(&Pawn),Deadline(FPlatformTime::Seconds()+25.) {}
    ~FDriveDodge() {
        if (bInstalled && Character.IsValid()) {
            Character->StopPlayerActions(EPlayerInterruption::Phase);
            Character->SampleCombat=MoveTemp(Original);
        }
    }
    bool Update() override {
        if (!Character.IsValid() || FPlatformTime::Seconds()>Deadline) {
            Test.AddError(FString::Printf(TEXT("Dodge execution lost character or timed out in phase %d"),Step)); return true;
        }
        auto* C=Character.Get();
        auto* Move=C->PlayerMovement();
        auto* PC=Cast<AExperimentPlayerController>(C->GetController());
        const auto Key=Move->GetMotionKey();
        if (!Step) {
            if (!PC || !PC->IsPlayerControlReady() || !C->CanPlay() || !Move->IsMotionGrounded()) return false;
            Original=C->SampleCombat;
            C->SampleCombat.BindLambda([this](const FSphericalMotionKey&) { return State; });
            bInstalled=true;
            State={true,false,false,{}};
            Test.TestFalse(TEXT("Missing threat inventory rejects a dodge"),C->RequestDodge());
            State.bComplete=true; State.bStaggered=true;
            Test.TestFalse(TEXT("A grounded player in confirmed stagger cannot dodge"),C->RequestDodge());
            State.bStaggered=false;
            const auto Prior=C->OrderOccurrence();
            if (!Test.TestTrue(TEXT("A complete empty inventory commits a ground quickstep"),C->RequestDodge())) return true;
            auto Present=C->OrderOccurrence();
            const auto Protection=Move->CaptureDodgeProtection(Key,Present);
            if (!Test.TestTrue(TEXT("Same-time impact before commit is vulnerable and a later impact receives scoped protection"),
                !Move->CaptureDodgeProtection(Key,Prior).bProtected && Protection.bProtected && Protection.DodgeSerial &&
                Protection.Occurred.Order==Present.Order && Protection.Binding==Key)) return true;
            Test.TestFalse(TEXT("The exact end of the quickstep window is excluded"),Move->CaptureDodgeProtection(
                Key,{Present.Seconds+C->GetPlayerConfig()->QuickstepProtection,Present.Order+1}).bProtected);
            PC->FlushPressedKeys();
            Test.TestTrue(TEXT("Focus loss preserves the already committed motion and protection"),
                Move->CaptureDodgeProtection(Key,C->OrderOccurrence()).DodgeSerial==Protection.DodgeSerial &&
                Move->MovementMode==MOVE_Custom);
            // Drive a bounded first physics step before sampling stagger. A latent
            // command can miss the entire quickstep during a single slow frame.
            const auto InitialPosition=C->GetActorLocation();
            Move->StartNewPhysics(.055f,0);
            const double Moved=FVector::Distance(C->GetActorLocation(),InitialPosition);
            if (!Test.TestTrue(TEXT("Custom movement sweeps the real capsule and aligns it to local gravity"),
                Moved>5. && Move->MovementMode==MOVE_Custom &&
                C->GetActorUpVector().Equals(-Move->GetGravityDirection(),.025))) return true;
            FMinimalViewInfo View;
            C->CalcCamera(0.f,View);
            const auto* Body=C->GetSilhouetteForTest();
            if (!Test.TestTrue(TEXT("The quickstep leans forward without inverting the visible torso"),
                Body && VisibleDodgeClearsRay(*Body,View) && Body->GetRelativeLocation().Z<-20. &&
                Body->GetUpVector().Dot(C->GetActorUpVector())>.8 &&
                Body->GetUpVector().Dot(C->GetActorUpVector())<.99)) return true;
            C->StopVoluntaryMotionForStagger();
            Test.TestTrue(TEXT("Stagger immediately restores the upright pose on the local sphere"),
                Body->GetUpVector().Equals(C->GetActorUpVector(),.001));
            const auto Interrupted=Move->CaptureDodgeProtection(Key,C->OrderOccurrence());
            Test.TestTrue(TEXT("Stagger interrupts displacement while its original protection still has a live interval"),
                Move->MovementMode!=MOVE_Custom && Interrupted.DodgeSerial==Protection.DodgeSerial && Interrupted.bProtected);
            ++Step;
        } else if (Step==1) {
            if (!Move->IsMotionGrounded()) return false;
            const auto First=Move->CaptureDodgeProtection(Key,C->OrderOccurrence()).DodgeSerial;
            const FVector Far=C->GetActorLocation()+FVector(0,3000,3000);
            State.ActiveSweeps={{ {Key.Run,3,Key.RecoveryGeneration,11,experiment::DodgeThreatKind::Horizontal},Far,Far+FVector(50,0,0),8. }};
            if (!Test.TestTrue(TEXT("A grounded repeat commits the complete horizontal threat roll"),C->RequestDodge())) return true;
            auto Now=C->OrderOccurrence();
            auto Current=Move->CaptureDodgeProtection(Key,Now);
            Test.TestTrue(TEXT("Roll replaces the previous instance immediately and uses its own longer protection"),
                Current.DodgeSerial>First && Current.bProtected && Move->CaptureDodgeProtection(Key,
                    {Now.Seconds+.5*(C->GetPlayerConfig()->QuickstepProtection+C->GetPlayerConfig()->RollProtection),Now.Order+1}).bProtected);
            Move->StartNewPhysics(.5f*C->GetPlayerConfig()->RollSeconds,0);
            FMinimalViewInfo View;
            C->CalcCamera(0.f,View);
            const auto* Body=C->GetSilhouetteForTest();
            if (!Test.TestTrue(TEXT("Halfway through a roll only the tucked body is upside down"),
                Body && VisibleDodgeClearsRay(*Body,View) && Body->GetRelativeLocation().Z<-35. &&
                Body->GetUpVector().Dot(C->GetActorUpVector())<-.96 && Move->MovementMode==MOVE_Custom &&
                C->GetActorUpVector().Equals(-Move->GetGravityDirection(),.025))) return true;
            C->StopPlayerActions(EPlayerInterruption::Phase);
            Test.TestTrue(TEXT("A phase stop unwinds the visual roll immediately"),
                Body->GetUpVector().Equals(C->GetActorUpVector(),.001));
            Test.TestFalse(TEXT("Phase stop releases every prior window"),Move->CaptureDodgeProtection(Key,C->OrderOccurrence()).bProtected);
            C->LaunchCharacter(-Move->GetGravityDirection()*400.f,false,false);
            ++Step;
        } else {
            if (Move->MovementMode!=MOVE_Falling) return false;
            Test.TestFalse(TEXT("The actual airborne capsule rejects a new dodge"),C->RequestDodge());
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentCharacter> Character;
    FSamplePlayerCombat Original;
    FPlayerCombatSnapshot State;
    double Deadline{};
    int32 Step{};
    bool bInstalled{};
};
}
bool FPlayerDodgeCheck::RunTest(const FString&) {
    for (const auto& Context:GEngine->GetWorldContexts()) {
        auto* W=Context.World();
        if (Context.WorldType!=EWorldType::Game || !W || !W->GetFirstPlayerController()) continue;
        if (auto* C=Cast<AExperimentCharacter>(W->GetFirstPlayerController()->GetPawn())) {
            ADD_LATENT_AUTOMATION_COMMAND(FDriveDodge(*this,*C));
            return true;
        }
    }
    AddError(TEXT("The game world must possess the real configured character"));
    return false;
}
#endif
