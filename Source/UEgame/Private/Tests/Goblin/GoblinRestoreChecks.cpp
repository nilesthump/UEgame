#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Goblin/GoblinFixture.h"
#include "Tests/Goblin/ChildPoseChecks.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGoblinRestoreCheck,"UEgame.B07.World.RestoreEncounter",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGoblinRetiredCheck,"UEgame.B07.World.RestoreRetiredEncounter",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
class FRestoreGoblinWorld final : public IAutomationLatentCommand
{
    using FStep=experiment::checkpoint::StepResult;
    FAutomationTestBase& Test;
    TSharedRef<FGoblinFixture> Fixture;
    const experiment::checkpoint::RestoreKey K{87,14,22,1,23};
    const double Deadline=FPlatformTime::Seconds()+60.;
    int32 Phase{};
    FSphericalMotionKey Initial;
    TWeakObjectPtr<ACharacter> PriorChild;
    FVector Place{};
    uint64 Goal{},Epoch{};
    experiment::GoblinTargetCursor Target;
    experiment::GoblinCadence Cadence;
    bool bRetireBeforePreflight{};
public:
    FRestoreGoblinWorld(FAutomationTestBase& InTest,TSharedRef<FGoblinFixture> In,bool bRetire=false)
        : Test(InTest),Fixture(MoveTemp(In)),bRetireBeforePreflight(bRetire) {}

    bool Update() override
    {
        auto& F=Fixture.Get();
        if (FPlatformTime::Seconds()>Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Encounter recovery timed out in phase %d, nav %d"),
                Phase,int32(F.Navigation->GetBuildStatus())));
            return true;
        }
        if (Phase==0)
        {
            if (!F.Navigation->GetPublishedRevision()) return false;
            F.bPlay=true;
            if (!Test.TestTrue(TEXT("A distant attack establishes a real directed fact"),
                F.DirectAt(*F.Encounter->GetGoblins()[0]))) return true;
            Phase=1;
            return false;
        }
        if (Phase==1)
        {
            for (auto* Actor:F.Encounter->GetGoblins())
            {
                const auto* Agent=CastChecked<AGoblinCharacter>(Actor);
                const auto& State=Agent->Behavior->State();
                if (!Agent->Driver()->IsFollowing(State.GoalRevision)) continue;
                Epoch=F.Navigation->GetBinding().Epoch;
                Initial=Agent->Life->GetBinding();
                Place=Agent->GetActorLocation();
                Target=F.Encounter->ReadTarget();
                Cadence=State.Cadence;
                Goal=State.GoalRevision;
                if (!Test.TestTrue(TEXT("Freeze and revoke a live pursuit"),CaptureAndDrain())) return true;
                Phase=2;
                break;
            }
            return false;
        }
        if (Phase==2)
        {
            auto& Nav=F.Navigation->GetCheckpointParticipant();
            const auto Status=Nav.RebuildBindings(K);
            if (Status==FStep::Deferred) return false;
            const auto* RestoredGoal=F.Navigation->GetRestoredGoal(Initial.Entity);
            if (!Test.TestTrue(TEXT("Rebuilt navigation holds only the logical goal from the old pursuit"),
                Status==FStep::Done && Nav.CaptureReadiness(K).has_value() && RestoredGoal &&
                RestoredGoal->GoalRevision==Goal && F.Navigation->GetBinding().Epoch!=Epoch)) return true;
            auto& AI=F.Encounter->GetCheckpointParticipant();
            auto& Combat=F.Combat->GetCheckpointParticipant();
            if (!Test.TestTrue(TEXT("Install six poses before CombatWorld samples its sweep origins"),
                F.Bind(1) && AI.RebuildBindings(K)==FStep::Done && Combat.RebuildBindings(K)==FStep::Done &&
                AI.RebuildBindings(K)==FStep::Done && AI.CaptureReadiness(K).has_value())) return true;
            const auto& Child=*CastChecked<AEncounterChild>(F.Encounter->GetChild());
            if (!Test.TestTrue(TEXT("Recovery retires the old pose and starts a new seated child before play"),
                !PriorChild.IsValid() && Child.Life->GetBinding().RecoveryGeneration==1 &&
                FChildPoseChecks::Seated(Child) && !FChildPoseChecks::InMotion(Child))) return true;
            const auto* Restored=CastChecked<AGoblinCharacter>(F.Encounter->GetGoblins()[int32(Initial.Entity)-3]);
            if (!Test.TestTrue(TEXT("No old handle, player execution replay or target reset"),
                F.Executions==1 && F.Encounter->ReadTarget()==Target && Restored->Behavior->State().Cadence==Cadence &&
                Restored->GetActorLocation().Equals(Place,.1) && !F.Combat->FindWeapon(Initial) &&
                F.Combat->FindWeapon(Restored->Life->GetBinding()) && !Restored->Driver()->IsFollowing(Goal))) return true;
            F.Root->SetMotionAdmission([](uint64 Run,uint64 Generation){return Run==87 && Generation==1;});
            F.bPlay=true;
            Phase=3;
            return false;
        }
        const auto* Agent=CastChecked<AGoblinCharacter>(F.Encounter->GetGoblins()[int32(Initial.Entity)-3]);
        const auto NewGoal=Agent->Behavior->State().GoalRevision;
        if (!Agent->Driver()->IsFollowing(NewGoal)) return false;
        Test.TestTrue(TEXT("A fresh Recast request replaces the restored intent"),
            NewGoal>Goal && !F.Navigation->GetRestoredGoal(Initial.Entity) &&
            Agent->Motion()->GetMotionKey().RecoveryGeneration==1 && F.Executions==1);
        F.bPlay=false;
        F.Combat->StopRun();
        F.Encounter->StopRun();
        F.Root->SetMotionAdmission({});
        F.Root->BindCheckpointRun(88,0);
        auto& AI=F.Encounter->GetCheckpointParticipant();
        auto Other=K;
        Other.run=88;
        Test.TestTrue(TEXT("An independent run refuses the old operation but may reuse its numeric generation"),
            F.Bind(0,88) && !AI.CaptureReadiness(K) && AI.CancelAndDrain(K)==FStep::Fault &&
            AI.CancelAndDrain(Other)==FStep::Done && AI.CancelAndDrain(Other)==FStep::Done);
        return true;
    }
private:
    bool CaptureAndDrain();
};

bool FRestoreGoblinWorld::CaptureAndDrain()
{
    using namespace experiment::checkpoint;
    auto& F=Fixture.Get();
    auto& Nav=F.Navigation->GetCheckpointParticipant();
    const CaptureBarrier B{87,0,14,15,F.Batch,double(F.World->GetTimeSeconds())};
    auto& Spatial=F.Root->GetCheckpointParticipant();
    auto& Combat=F.Combat->GetCheckpointParticipant();
    auto& AI=F.Encounter->GetCheckpointParticipant();
    FCheckpointWorldInventory Roster;
    if (!Test.TestTrue(TEXT("Exactly eleven initial entities belong to this encounter"),
        AI.AppendInventory(experiment::ExperimentPhase::Rescue,nullptr,Roster) && Roster.Entities.Num()==11)) return false;
    Roster.Entities.Add({1,1,EntityState::Present,true});
    Roster.Entities.Add({20,1,EntityState::Present,true});
    const DomainVersion Domains[]{Spatial.GetVersion(),Nav.GetVersion(),Combat.GetVersion(),AI.GetVersion()};
    const CheckpointManifest M{B,F.Root->GetSpatialRevision(),Domains,
        std::span<const EntityVersion>(Roster.Entities.GetData(),Roster.Entities.Num())};
    FreezeProof S,N,C,A;
    if (!Test.TestTrue(TEXT("All domains freeze behind one stable combat batch"),
        Spatial.FreezeForCapture(B,S)==StepResult::Done && Nav.FreezeForCapture(B,N)==StepResult::Done &&
        Combat.FreezeForCapture(B,C)==StepResult::Done &&
        AI.FreezeForCapture(B,A)==StepResult::Done)) return false;
    PriorChild=F.Encounter->GetChild();
    Test.TestTrue(TEXT("The checkpoint freeze also holds the child's pose and animation clock"),
        FChildPoseChecks::Still(*F.Encounter));
    const auto Space=Spatial.CaptureCheckpointValue(M,S);
    const auto Route=Nav.CaptureCheckpointValue(M,N);
    const auto Fight=Combat.CaptureCheckpointValue(M,C);
    const auto Saved=AI.CaptureCheckpointValue(M,A);
    AI.ReleaseFreeze(B);
    Combat.ReleaseFreeze(B);
    Nav.ReleaseFreeze(B);
    Spatial.ReleaseFreeze(B);
    TArray<uint8> Bytes;
    if (!Test.TestTrue(TEXT("The live cursor and six poses encode together"),
        Space && Route && !Route->Goals.IsEmpty() && Fight && Saved && FGoblinCheckpointValue::Encode(*Saved,Bytes))) return false;
    const auto Value=FGoblinCheckpointValue::Decode(Bytes);
    if (bRetireBeforePreflight)
    {
        F.bPlay=false;
        F.Combat->StopRun();
        F.Encounter->StopRun();
        FCheckpointEnvelope SavedWorld;
        SavedWorld.Barrier=B;
        SavedWorld.Session.state.phase=experiment::ExperimentPhase::Rescue;
        SavedWorld.Session.lastSettledBatch=B.stableBatch;
        SavedWorld.SpatialRevision=M.spatialRevision;
        SavedWorld.Domains.Add({Domains[3],Bytes});
        TArray<uint8> CombatBytes;
        if (!FCombatCheckpointValue::Encode(*Fight,CombatBytes)) return false;
        SavedWorld.Domains.Add({Domains[2],CombatBytes});
        FCheckpointWorldInventory Recovered,Invalid;
        if (!Test.TestTrue(TEXT("The durable rescue preflights after the town has released its actors"),
            !F.Encounter->IsReady() && !F.Encounter->GetChild() && !F.Combat->IsCombatReady() &&
            !AI.AppendInventory(experiment::ExperimentPhase::Rescue,nullptr,Invalid) &&
            AI.AppendInventory(experiment::ExperimentPhase::Rescue,&SavedWorld,Recovered) &&
            Combat.AppendInventory(&SavedWorld,Recovered) && Recovered.Entities.Num()==12 &&
            Combat.ValidateCheckpointValue(*Fight,M,K))) return false;
        ++SavedWorld.Barrier.run;
        if (!Test.TestFalse(TEXT("A detached roster cannot preflight another run"),
            AI.AppendInventory(experiment::ExperimentPhase::Rescue,&SavedWorld,Invalid))) return false;
    }
    Bytes.Pop();
    if (!Test.TestTrue(TEXT("Reject truncation before revoking the current encounter"),
        Value && AI.ValidateCheckpointValue(*Value,M,K) && !FGoblinCheckpointValue::Decode(Bytes))) return false;
    auto Bad=*Value;
    Bad.Members[2].Entity=Bad.Members[1].Entity;
    if (!Test.TestFalse(TEXT("Reject a duplicated goblin"),AI.ValidateCheckpointValue(Bad,M,K))) return false;
    Bad=*Value;
    Bad.Members[1].Behavior.Pickup.mode=experiment::PickupMode::Seeking;
    if (!Test.TestFalse(TEXT("A retry requires a valid attempt and obstacle revision"),
        AI.ValidateCheckpointValue(Bad,M,K))) return false;
    if (!Test.TestTrue(TEXT("Drain old callbacks and stage new data"),
        AI.CancelAndDrain(K)==StepResult::Done && AI.RestoreCheckpointValue(*Value,M,K)==StepResult::Done &&
        Combat.CancelAndDrain(K)==StepResult::Done && Combat.RestoreCheckpointValue(*Fight,M,K)==StepResult::Done &&
        Nav.CancelAndDrain(K)==StepResult::Done && Nav.RestoreCheckpointValue(*Route,M,K)==StepResult::Done &&
        Spatial.CancelAndDrain(K)==StepResult::Done && Spatial.RestoreCheckpointValue(*Space,M,K)==StepResult::Done &&
        Spatial.RebuildBindings(K)==StepResult::Done)) return false;
    F.bPlay=false;
    F.Combat->StopRun();
    F.Encounter->StopRun();
    return true;
}
}

bool FGoblinRestoreCheck::RunTest(const FString&)
{
    const auto F=MakeShared<FGoblinFixture>();
    if (!TestTrue(TEXT("Open an isolated rescue world"),F->Open())) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FRestoreGoblinWorld(*this,F));
    return true;
}

bool FGoblinRetiredCheck::RunTest(const FString&)
{
    const auto F=MakeShared<FGoblinFixture>();
    if (!TestTrue(TEXT("Open a rescue world before retiring its actors"),F->Open())) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FRestoreGoblinWorld(*this,F,true));
    return true;
}
#endif
