#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Combat/CombatWorldFixture.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Goblin/UnarmedAttackComponent.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGoblinUnarmedCheck,"UEgame.B07.World.Unarmed",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FGoblinUnarmedCheck::RunTest(const FString&)
{
    using Kind=experiment::DodgeThreatKind;
    FCombatWorldFixture F;
    FCombatEncounterPort Targets;
    Targets.Current=[&](){return FCombatTarget{F.Keys[0],1};};
    Targets.OnDirected=[](const FCombatExecution&){};
    Targets.CanStart=[](FSphericalMotionKey,FCombatTarget,FVector,Kind){return true;};
    Targets.Resolved=[](FSphericalMotionKey,FCombatTarget,Kind,bool){};
    if (!F.Open({216,0,0},{900,350,0},{1200,650,0},MoveTemp(Targets))) return false;
    auto* Agent=F.Characters[2];
    auto* Motion=Agent->GetCharacterMovement();
    auto* Punch=NewObject<UUnarmedAttackComponent>(Agent);
    Punch->RegisterComponent();
    auto* Config=NewObject<UGoblinConfig>(Agent);
    const auto Key=F.Keys[2];
    if (!TestTrue(TEXT("The combat owner accepts a single punch provider"),
        F.Driver->BindUnarmed(Key,Punch->Bind(Key,*Config)))) return false;
    for (auto* Move:{F.Hero->GetCharacterMovement(),Motion})
    {
        Move->bRunPhysicsWithNoController=true;
        Move->SetMovementMode(MOVE_Falling);
        for (int32 I=0;I<60 && Move->IsFalling();++I) Move->StartNewPhysics(.016f,0);
    }
    const auto* Club=F.Driver->FindWeapon(Key);
    if (!TestTrue(TEXT("A parry launches a real character and releases its own club"),
        F.Driver->RequestNpcAttack(Key,-FVector::ForwardVector,Kind::Horizontal) &&
        F.Queue(EPlayerAttack::Horizontal) && F.Step(.02f) && F.Step(.2f) &&
        Club->ReadWeapon().bDropped && F.Vital[2]->IsAirborneAfterParry() && Motion->HandlePendingLaunch())) return false;
    if (!TestFalse(TEXT("No mid-flight pickup"),F.Driver->RequestPickup(Key,10000))) return false;
    for (int32 I=0;I<180 && F.Vital[2]->IsAirborneAfterParry();++I)
    {
        Motion->StartNewPhysics(.016f,0);
        if (!F.Step(.016f)) return false;
    }
    if (!TestTrue(TEXT("A live landing and a resting club precede unarmed combat"),
        !F.Vital[2]->IsAirborneAfterParry() && Motion->IsMovingOnGround() && Club->ReadWeapon().bResting)) return false;
    // Feed an eligible fallback request at a known separation. The separate
    // rule checks cover retry policy. Contacts and damage here are not faked.
    const auto Origin=Agent->GetActorLocation();
    F.Hero->SetActorLocation(Origin-FVector(97,0,0),false,nullptr,ETeleportType::TeleportPhysics);
    if (!TestTrue(TEXT("Windup is a visible threat and produces no early contact"),
        F.Driver->RequestNpcAttack(Key,-FVector::ForwardVector,Kind::Unarmed) && F.Step(.01f) &&
        F.Step(.25f) && Punch->Phase()==ECombatAttackPhase::Windup &&
        F.Driver->CaptureThreats(F.Keys[0]).ActiveSweeps.Num()==1 &&
        F.Vital[0]->CaptureState().State.health==F.Data->PlayerHealth &&
        !F.Driver->RequestPickup(Key,10000))) return false;
    if (!TestTrue(TEXT("One punch hits through CombatWorld exactly once without player execution facts"),
        F.Step(.20f) && F.Step(.05f) && F.Batches.Last().Executions.IsEmpty() &&
        F.Vital[0]->CaptureState().State.health==F.Data->PlayerHealth-F.Data->PunchDamage &&
        Punch->Phase()==ECombatAttackPhase::Recovery &&
        F.Driver->CaptureThreats(F.Keys[0]).ActiveSweeps.IsEmpty() && !F.Driver->RequestPickup(Key,10000))) return false;
    if (!F.Step(.5f) || Punch->Phase()!=ECombatAttackPhase::Idle) return false;
    const auto ClubLocation=Club->GetActorLocation();
    Agent->SetActorLocation(ClubLocation+FVector(0,0,85),false,nullptr,ETeleportType::TeleportPhysics);
    return TestTrue(TEXT("After recovery the owner can pick up its original club"),
        F.Driver->RequestPickup(Key,Config->PickupReachCm) && !Club->ReadWeapon().bDropped);
}
#endif
