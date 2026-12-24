#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Goblin/GoblinFixture.h"
#include "Tests/Goblin/ChildPoseChecks.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGoblinEncounterCheck,"UEgame.B07.World.Encounter",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
class FRunGoblinEncounter final : public IAutomationLatentCommand
{
public:
    FRunGoblinEncounter(FAutomationTestBase& InTest,TSharedRef<FGoblinFixture> InWorld)
        : Test(InTest),Fixture(MoveTemp(InWorld)),Deadline(FPlatformTime::Seconds()+60.) {}
    bool Update() override
    {
        using Target=experiment::EncounterTarget;
        auto& F=Fixture.Get();
        auto& AI=*F.Encounter;
        if (!AI.IsReady()) { Test.AddError(TEXT("Live encounter lost its binding")); return true; }
        auto* Child=CastChecked<AEncounterChild>(AI.GetChild());
        const auto Agents=AI.GetGoblins();
        int32 Windup=0;
        for (auto* Actor:Agents)
        {
            auto* Agent=CastChecked<AGoblinCharacter>(Actor);
            const auto K=Agent->Life->GetBinding();
            const auto* Club=F.Combat->FindWeapon(K);
            if (!Club || Club->ReadWeapon().Entity!=K.Entity+18 || Club->ReadWeapon().bDropped ||
                !Agent->Life->IsAlive()) { Test.AddError(TEXT("Invalid live club roster")); return true; }
            if (Club->Phase()==ECombatAttackPhase::Windup) ++Windup;
            if (Agent->Driver()->IsFollowing(Agent->Behavior->State().GoalRevision)) Routed.Add(K.Entity);
        }
        if (FPlatformTime::Seconds()>Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Encounter timed out in phase %d, routes %d, nav %d, windups %d, hp %.2f"),
                Phase,Routed.Num(),int32(F.Navigation->GetBuildStatus()),Windup,Child->Life->CaptureState().State.health));
            for (auto* Actor:Agents)
            {
                auto* Agent=CastChecked<AGoblinCharacter>(Actor);
                Test.AddInfo(FString::Printf(TEXT("Entity %llu goal %llu grounded %d remaining %.2f"),
                    Agent->Life->GetBinding().Entity,Agent->Behavior->State().GoalRevision,
                    int32(Agent->Motion()->IsMotionGrounded()),FVector::Dist(Actor->GetActorLocation(),Child->GetActorLocation())));
            }
            return true;
        }
        if (Phase==0)
        {
            if (!F.Navigation->GetPublishedRevision()) return false;
            F.bPlay=true;
            Phase=1;
            return false;
        }
        if (Phase==1)
        {
            bObservedMotion|=FChildPoseChecks::InMotion(*Child);
            if (Windup<2) return false;
            if (!Test.TestTrue(TEXT("The live encounter drives the child's seated sobbing pose"),
                bObservedMotion && FChildPoseChecks::Seated(*Child))) return true;
            if (!Test.TestTrue(TEXT("Five real routes, simultaneous attacks before any player action"),
                Routed.Num()==5 && !F.Executions && AI.ReadTarget().target==Target::Child &&
                FVector::Dist(Agents[0]->GetActorLocation(),Child->GetActorLocation())<160.)) return true;
            if (!Test.TestTrue(TEXT("A distant sword miss redirects the group in the combat step"),
                F.DirectAt(*Agents[0]) && AI.ReadTarget().target==Target::Player && AI.ReadTarget().revision==2 &&
                AI.ReadTarget().lastDirected==1 && F.Executions==1)) return true;
            for (auto* Actor:Agents)
            {
                const auto* Agent=CastChecked<AGoblinCharacter>(Actor);
                if (!Test.TestTrue(TEXT("Old windups and path requests were retired"),
                    F.Combat->FindWeapon(Agent->Life->GetBinding())->Phase()!=ECombatAttackPhase::Windup &&
                    !Agent->Driver()->IsFollowing(Agent->Behavior->State().GoalRevision))) return true;
            }
            F.Hero->SetActorLocation(F.Start-FVector(1450,0,0),false,nullptr,ETeleportType::TeleportPhysics);
            Phase=2;
            return false;
        }
        if (Phase==2)
        {
            if (AI.ReadTarget().target!=Target::Child) return false;
            if (!Test.TestTrue(TEXT("Leaving the event arc causes one real transition"),AI.ReadTarget().revision==3)) return true;
            F.Hero->SetActorLocation(F.Start,false,nullptr,ETeleportType::TeleportPhysics);
            Phase=3;
            return false;
        }
        if (AI.ReadTarget().target!=Target::None) return false;
        Test.TestTrue(TEXT("Re-entry alone cannot pull the group. Child death leaves no new victim"),
            AI.ReadTarget().revision==4 && !Child->Life->IsAlive() && F.Executions==1);
        Test.TestTrue(TEXT("No sobbing, raised arms or tear markers survive in the observed fallen pose"),
            FChildPoseChecks::Fallen(*Child));
        return true;
    }
private:
    FAutomationTestBase& Test;
    TSharedRef<FGoblinFixture> Fixture;
    TSet<uint64> Routed;
    double Deadline;
    int32 Phase{};
    bool bObservedMotion{};
};
}

bool FGoblinEncounterCheck::RunTest(const FString&)
{
    const auto F=MakeShared<FGoblinFixture>();
    if (!TestTrue(TEXT("Assembled five controllers, child, weapons and CombatWorld"),F->Open())) return false;
    if (!TestTrue(TEXT("Paused encounter holds the pose"),FChildPoseChecks::Still(*F->Encounter)) ||
        !TestTrue(TEXT("A full sob moves both arm segments but keeps grounded feet, capsule and observation points"),
            FChildPoseChecks::Cycle(*CastChecked<AEncounterChild>(F->Encounter->GetChild())))) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FRunGoblinEncounter(*this,F));
    return true;
}
#endif
