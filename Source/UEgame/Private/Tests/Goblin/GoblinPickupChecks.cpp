#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Goblin/GoblinFixture.h"
#include "Components/BoxComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGoblinPickupCheck,"UEgame.B07.World.PickupFallback",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
class FExerciseGoblinPickup final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TSharedRef<FGoblinFixture> Fixture;
    const double Deadline=FPlatformTime::Seconds()+45.;
    int32 Phase{};
    TWeakObjectPtr<UBoxComponent> Barrier;
    FVector Approach{},BlockedAt{};
    uint64 Attempt{},Goal{};
    double RetryAt{};
    bool bDelayed{},bPunched{},bRetried{};
public:
    FExerciseGoblinPickup(FAutomationTestBase& InTest,TSharedRef<FGoblinFixture> In)
        : Test(InTest),Fixture(MoveTemp(In)) {}

    bool Update() override
    {
        using Mode=experiment::PickupMode;
        auto& F=Fixture.Get();
        if (!F.Encounter->IsReady()) { Test.AddError(TEXT("Encounter lost its binding")); return true; }
        auto* Agent=CastChecked<AGoblinCharacter>(F.Encounter->GetGoblins()[0]);
        const auto K=Agent->Life->GetBinding();
        const auto* Club=F.Combat->FindWeapon(K);
        const auto& State=Agent->Behavior->State();
        const auto& Pickup=State.Pickup;
        const double Now=F.World->GetTimeSeconds();
        const FVector Here=Agent->GetActorLocation(),Up=Agent->GetActorUpVector();
        const auto* Player=F.Hero->FindComponentByClass<UExperimentCombatantComponent>();
        if (!Club || !Player) { Test.AddError(TEXT("Missing physical encounter participant")); return true; }
        if (FPlatformTime::Seconds()>Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Pickup phase %d timed out, mode %d attempt %llu goal %llu club %.1f cm "
                "resting %d grounded %d player %.1f cm weapon phase %d punch %d hp %.1f"),
                Phase,int32(Pickup.mode),Pickup.attempt,State.GoalRevision,FVector::Dist(Here,Club->GetActorLocation()),
                int32(Club->ReadWeapon().bResting),int32(Agent->Motion()->IsMotionGrounded()),
                FVector::Dist(Here,F.Hero->GetActorLocation()),int32(Club->Phase()),int32(Agent->Punch->Phase()),
                Player->CaptureState().State.health));
            return true;
        }
        if (Phase==0)
        {
            if (!F.Navigation->GetPublishedRevision() || !Agent->Motion()->IsMotionGrounded()) return false;
            F.bPlay=true;
            // Keep the short windup observable even on slow test machines.
            // All time and all contacts still advance through CombatWorld.
            F.Combat->SetComponentTickEnabled(false);
            if (!Test.TestTrue(TEXT("Player draws the group with an actual distant swing"),F.DirectAt(*Agent))) return true;
            F.Combat->TickComponent(.45f,LEVELTICK_All,&F.Combat->PrimaryComponentTick);
            F.Hero->SetActorLocationAndRotation(Here+Agent->GetActorRightVector()*216.,Agent->GetActorQuat(),
                false,nullptr,ETeleportType::TeleportPhysics);
            Phase=1;
            return false;
        }
        if (Phase==1)
        {
            F.Combat->TickComponent(.016f,LEVELTICK_All,&F.Combat->PrimaryComponentTick);
            if (Club->Phase()!=ECombatAttackPhase::Windup) return false;
            if (!Test.TestTrue(TEXT("Parry the AI's own first horizontal attack"),
                !Club->ReadWeapon().Swing->bVertical && F.DirectAt(*Agent))) return true;
            F.Combat->TickComponent(.20f,LEVELTICK_All,&F.Combat->PrimaryComponentTick);
            if (!Test.TestTrue(TEXT("The blade crossing releases the original club and launches its owner"),
                Club->ReadWeapon().bDropped && Agent->Life->IsAirborneAfterParry() && Pickup.attempt==0)) return true;
            F.Hero->SetActorLocationAndRotation(F.Start,FQuat::Identity,false,nullptr,ETeleportType::TeleportPhysics);
            F.Combat->SetComponentTickEnabled(true);
            Phase=2;
            return false;
        }
        if (Phase==2)
        {
            if (Agent->Life->IsAirborneAfterParry())
            {
                if (!Test.TestTrue(TEXT("No pickup before the landing is settled"),!Pickup.attempt)) return true;
                return false;
            }
            if (Pickup.mode!=Mode::Seeking) return false;
            if (!Test.TestTrue(TEXT("An actual Recast route exists after the first settled landing"),
                Agent->Life->CaptureState().ConsumedLaunch==1 && Agent->Life->IsAlive() &&
                Club->ReadWeapon().bResting && Agent->Driver()->IsFollowing(State.GoalRevision))) return true;
            Attempt=Pickup.attempt;
            Goal=State.GoalRevision;
            BlockedAt=Here;
            Approach=FVector::VectorPlaneProject(Club->GetActorLocation()-Here,Up).GetSafeNormal();
            // Install a physical obstruction across an already accepted route.
            // It is deliberately absent from the chart, so replanning cannot
            // substitute a NoPath verdict for the no-progress timeout.
            auto* Box=NewObject<UBoxComponent>(F.Root);
            Barrier=Box;
            Box->SetBoxExtent(FVector(6,120,110));
            Box->SetCanEverAffectNavigation(false);
            Box->SetCollisionProfileName(TEXT("BlockAll"));
            Box->SetWorldLocationAndRotation(Here+Approach*110.,FRotationMatrix::MakeFromZX(Up,Approach).ToQuat());
            Box->RegisterComponent();
            Phase=3;
            return false;
        }
        if (Phase==3)
        {
            if (!Test.TestTrue(TEXT("A blocked pursuit cannot teleport or replace a club"),
                Pickup.attempt==Attempt && Club->ReadWeapon().bDropped && (Here-BlockedAt).Dot(Approach)<105.)) return true;
            if (Pickup.mode==Mode::Seeking)
            {
                bDelayed|=Now-Pickup.progressAt>.25;
                return false;
            }
            if (!Test.TestTrue(TEXT("The same pickup attempt stalls against the wall and unlocks fists"),
                bDelayed && Pickup.mode==Mode::Unarmed && Now-Pickup.progressAt>=F.Config->StallSeconds &&
                Pickup.retryAt>Now && (Here-BlockedAt).Dot(Approach)>10.)) return true;
            RetryAt=Pickup.retryAt;
            const auto Side=FVector::CrossProduct(Up,Approach).GetSafeNormal();
            F.Hero->SetActorLocationAndRotation(Here+Side*94.,Agent->GetActorQuat(),false,nullptr,ETeleportType::TeleportPhysics);
            Phase=4;
            return false;
        }
        if (Phase==4)
        {
            if (Agent->Punch->Phase()==ECombatAttackPhase::Windup)
                bPunched=F.Combat->CaptureThreats(F.Hero->PlayerMovement()->GetMotionKey()).ActiveSweeps.Num()>0;
            if (Player->CaptureState().State.health==F.Fight->PlayerHealth) return false;
            if (!Test.TestTrue(TEXT("The AI lands one unarmed hit while the blocked club is untouched"),
                bPunched && Pickup.mode==Mode::Unarmed && Pickup.attempt==Attempt && Club->ReadWeapon().bDropped &&
                Player->CaptureState().State.health==F.Fight->PlayerHealth-F.Fight->PunchDamage &&
                F.Executions==2 && Barrier.IsValid())) return true;
            Barrier->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            F.Hero->SetActorLocationAndRotation(F.Start,FQuat::Identity,false,nullptr,ETeleportType::TeleportPhysics);
            Phase=5;
            return false;
        }
        if (Pickup.mode==Mode::Seeking)
        {
            if (!Test.TestTrue(TEXT("A new attempt waits for the retry time, recovery, and a new route"),
                Now>=RetryAt && Pickup.attempt==Attempt+1 && State.GoalRevision>Goal &&
                Agent->Punch->Phase()==ECombatAttackPhase::Idle)) return true;
            bRetried=true;
        }
        if (Club->ReadWeapon().bDropped) return false;
        Test.TestTrue(TEXT("Physical pickup restored exactly this owner and did not issue another player action"),
            bRetried && Pickup.mode==Mode::Held && Pickup.attempt==Attempt+1 && Club->ReadWeapon().Entity==21 &&
            Club->ReadWeapon().Bearer==FCombatDataMapper::ToCore(K) && F.Executions==2);
        return true;
    }
};
}

bool FGoblinPickupCheck::RunTest(const FString&)
{
    const auto F=MakeShared<FGoblinFixture>();
    if (!TestTrue(TEXT("Open an independent encounter world"),F->Open())) return false;
    // Synchronize the two visible swings. Keep the other four agents live
    // but outside their initial attack window for the duration of this test.
    F->Fight->ClubSeconds=F->Fight->SwordSeconds;
    F->Fight->ClubWindupSeconds=.01;
    F->Config->ClubReachCm=224.;
    F->Config->FirstStrikeSeconds=.60;
    F->Config->InitialSpacingSeconds=90.;
    F->Config->StallSeconds=.70;
    F->Config->RetrySeconds=1.65;
    ADD_LATENT_AUTOMATION_COMMAND(FExerciseGoblinPickup(*this,F));
    return true;
}
#endif
