#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Combat/CombatWorldFixture.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatFallenCheck,"UEgame.B06.World.FallenContact",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatFallenCheck::RunTest(const FString&)
{
    FCombatWorldFixture F;
    if (!F.Open({92,0,0},{1000,600,0},{480,0,0})) return false;
    auto* Body=F.Characters[2]->GetCapsuleComponent();
    const auto WorldResponse=Body->GetCollisionResponseToChannel(ECC_WorldStatic);
    const auto CrossesBody=[&]()
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(FallenMovement),false,F.Hero);
        FHitResult Hit;
        const auto Side=FVector::RightVector*140.;
        const auto Center=F.Characters[2]->GetActorLocation();
        return F.World->SweepSingleByChannel(Hit,Center-Side,Center+Side,FQuat::Identity,ECC_Pawn,
            FCollisionShape::MakeCapsule(34.f,80.f),Params) && Hit.GetComponent()==Body;
    };
    if (!TestTrue(TEXT("A living goblin blocks the crossing lane and a muzzle within its capsule"),
        CrossesBody() && F.Queue(EPlayerAttack::Rock) && F.Step(.01f) &&
        F.Batches.Last().Executions.IsEmpty() && F.NextEntity==100)) return false;
    if (!TestTrue(TEXT("A real swing fells the close attacker without removing its support or identity"),
        F.Queue(EPlayerAttack::Horizontal) && F.Step(.01f) && F.Step(.17f) && !F.Vital[2]->IsAlive() &&
        !CrossesBody() && Body->IsQueryCollisionEnabled() &&
        Body->GetCollisionResponseToChannel(ECC_WorldStatic)==WorldResponse &&
        F.Driver->FindWeapon(F.Keys[2]) && F.Vital[3]->IsAlive())) return false;
    return TestTrue(TEXT("A new round clears the fallen actor and hits the next living opponent"),
        F.Queue(EPlayerAttack::Rock) && F.Step(.01f) && F.Batches.Last().Executions.Num()==1 &&
        F.NextEntity==101 && F.Step(.22f) && !F.Vital[3]->IsAlive() && F.Vital[1]->IsAlive());
}
#endif
