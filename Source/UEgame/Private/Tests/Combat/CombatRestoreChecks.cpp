#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Combat/CombatWorldFixture.h"
#include "Misc/AutomationTest.h"

namespace
{
bool RestoreCombatBindings(FAutomationTestBase& Test,FCombatWorldFixture& F,
    const FSphericalCheckpointValue& SpatialValue,const FCombatCheckpointValue& Saved,
    const experiment::checkpoint::CheckpointManifest& Manifest,const experiment::checkpoint::RestoreKey& Target)
{
    using namespace experiment::checkpoint;
    auto& Space=F.Root->GetCheckpointParticipant();
    auto& Combat=F.Driver->GetCheckpointParticipant();
    if (Combat.CancelAndDrain(Target)!=StepResult::Done ||
        Combat.RestoreCheckpointValue(Saved,Manifest,Target)!=StepResult::Done ||
        Space.CancelAndDrain(Target)!=StepResult::Done ||
        Space.RestoreCheckpointValue(SpatialValue,Manifest,Target)!=StepResult::Done ||
        Space.RebuildBindings(Target)!=StepResult::Done) return false;
    F.Driver->StopRun();
    auto* Config=F.Hero->GetPlayerConfig();
    FCombatWorldBindings Bind;
    Bind.SwordEntity=20;
    Bind.Gameplay=[](){return true;};
    Bind.Clock=[&]{return std::optional{experiment::ExperimentMoment{F.Now,F.Now}};};
    Bind.ReserveProjectile=[&](){return ++F.NextEntity;};
    Bind.CommitBatch=[&](const FCombatBatch& Batch){F.Batches.Add(Batch);return true;};
    Bind.Environment.CutLimitCm=5.;
    for (int32 I=0;I<F.Keys.Num();++I)
    {
        auto& K=F.Keys[I];
        ++K.BindingRevision;
        ++K.RecoveryGeneration;
        if (!I)
        {
            Bind.PlayerKey=K;
            if (!Config || !F.Hero->ResetForRun(K,*F.Root,*Config,[]{return true;},[&]{return F.Now;})) return false;
        }
        else Bind.Participants.Add({K,F.Characters[I],I==1 ? uint64(0) : uint64(I+20)});
        if (!F.Vital[I]->ResetForRun(K,Saved.Members[I].Life.State.role,*F.Data)) return false;
    }
    return Test.TestTrue(TEXT("A new generation restores the established identities without rerunning inputs"),
        F.Driver->BindRun(*F.Hero,*F.Root,*F.Data,MoveTemp(Bind)) &&
        Combat.RebuildBindings(Target)==StepResult::Done && Combat.RebuildBindings(Target)==StepResult::Done &&
        Combat.CaptureReadiness(Target).has_value());
}
}

bool FCombatWorldFixture::CheckConsumedLanding(FAutomationTestBase& Test)
{
    using namespace experiment::checkpoint;
    const auto Before=Vital[2]->CaptureState();
    if (!Test.TestTrue(TEXT("Only a real consumed launch can enter the landing checkpoint"),
        Before.LaunchSerial==1 && Before.ConsumedLaunch==1 &&
        Before.State.health>0 && Before.State.health<Data->GoblinHealth)) return false;

    const CaptureBarrier Barrier{81,0,17,18,uint64(Batches.Num()),Now};
    auto& Space=Root->GetCheckpointParticipant();
    auto& Combat=Driver->GetCheckpointParticipant();
    const DomainVersion Versions[]{Space.GetVersion(),Combat.GetVersion()};
    std::vector<EntityVersion> Ledger;
    for (const auto& Key:Keys) Ledger.push_back({Key.Entity,1,EntityState::Present,true});
    for (uint64 Id=20;Id<=26;++Id) if (Id!=21) Ledger.push_back({Id,1,EntityState::Present,true});
    const CheckpointManifest Manifest{Barrier,Root->GetSpatialRevision(),Versions,Ledger};
    FreezeProof A,B;
    if (!Test.TestTrue(TEXT("Freeze the two participating domains after the first landing"),
        Space.FreezeForCapture(Barrier,A)==StepResult::Done && Combat.FreezeForCapture(Barrier,B)==StepResult::Done))
        return false;
    const auto Map=Space.CaptureCheckpointValue(Manifest,A);
    const auto Actors=Combat.CaptureCheckpointValue(Manifest,B);
    Combat.ReleaseFreeze(Barrier);
    Space.ReleaseFreeze(Barrier);

    TArray<uint8> Bytes;
    if (!Test.TestTrue(TEXT("Serialize the completed landing"),Map && Actors && FCombatCheckpointValue::Encode(*Actors,Bytes)))
        return false;
    const auto Saved=FCombatCheckpointValue::Decode(Bytes);
    const RestoreKey Target{81,17,19,1,20};
    if (!Test.TestTrue(TEXT("The charge and its consumed serial survive the codec"),
        Saved && Saved->Members.Num()==Keys.Num() && Saved->Members[2].Life.LaunchSerial==1 &&
        Saved->Members[2].Life.ConsumedLaunch==1 && Combat.ValidateCheckpointValue(*Saved,Manifest,Target))) return false;
    if (!RestoreCombatBindings(Test,*this,*Map,*Saved,Manifest,Target)) return false;
    auto Stable=[&] {
        const auto& After=Vital[2]->CaptureState();
        return After.LaunchSerial==Before.LaunchSerial && After.ConsumedLaunch==Before.ConsumedLaunch &&
            After.State.health==Before.State.health && After.State.revision==Before.State.revision &&
            Vital[2]->GetBinding()==Keys[2] && Keys[2].RecoveryGeneration==1;
    };
    if (!Test.TestTrue(TEXT("Rebinding leaves the paid landing unchanged"),Stable())) return false;
    FHitResult Duplicate;
    Duplicate.bBlockingHit=true;
    Characters[2]->Landed(Duplicate);
    if (!Test.TestTrue(TEXT("The new generation ignores a repeated landing"),Step(.03f) && Stable())) return false;
    FWorldAudioFrame Output;
    Output.World={81,1,1};
    Driver->AppendAudioFrame(Output);
    Test.AddInfo(FString::Printf(TEXT("Consumed landing after restore: serial=%llu revision=%llu health=%.3f cues=%d"),
        Before.ConsumedLaunch,Before.State.revision,Before.State.health,Output.Events.Num()));
    return Test.TestTrue(TEXT("Neither rebuilding nor a stale landing queues another damage cue"),Output.Events.IsEmpty());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRestoreCheck,"UEgame.B06.World.RestoreCombat",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatRestoreCheck::RunTest(const FString&)
{
    using namespace experiment::checkpoint;
    using Move=EPlayerAttack;
    FCombatWorldFixture F;
    if (!F.Open({0,130,0},{800,350,0},{820,0,0})) return false;
    if (!TestTrue(TEXT("An active club has already damaged the player once"),
        F.Driver->RequestNpcAttack(F.Keys[2],-FVector::RightVector,experiment::DodgeThreatKind::Horizontal) &&
        F.Step(.02f) && F.Step(.17f) && F.Vital[0]->CaptureState().State.health==F.Data->PlayerHealth-F.Data->ClubDamage))
        return false;
    if (!TestTrue(TEXT("Two casts and a swing share an ordered source identity"),
        F.Queue(Move::Vertical,-FVector::ForwardVector) && F.Queue(Move::Rock) && F.Queue(Move::Rock,-FVector::UpVector) &&
        F.Step(.01f) && F.Batches.Last().Executions.Num()==3 && F.Step(.05f))) return false;
    const auto Stable=uint64(F.Batches.Num());
    const CaptureBarrier Barrier{81,0,17,18,Stable,F.Now};
    auto& Space=F.Root->GetCheckpointParticipant();
    auto& Combat=F.Driver->GetCheckpointParticipant();
    const DomainVersion Versions[]{Space.GetVersion(),Combat.GetVersion()};
    std::vector<EntityVersion> Ledger;
    for (const auto& Key:F.Keys) Ledger.push_back({Key.Entity,1,EntityState::Present,true});
    for (uint64 Id=20;Id<=26;++Id) if (Id!=21) Ledger.push_back({Id,1,EntityState::Present,true});
    Ledger.push_back({101,1,EntityState::Present,false});
    Ledger.push_back({102,1,EntityState::Retired,false});
    const CheckpointManifest Manifest{Barrier,F.Root->GetSpatialRevision(),Versions,Ledger};
    FreezeProof A,B;
    if (!TestTrue(TEXT("Combat freezes behind the same spatial barrier"),
        Space.FreezeForCapture(Barrier,A)==StepResult::Done && Combat.FreezeForCapture(Barrier,B)==StepResult::Done)) return false;
    const auto SpatialValue=Space.CaptureCheckpointValue(Manifest,A);
    const auto Captured=Combat.CaptureCheckpointValue(Manifest,B);
    Combat.ReleaseFreeze(Barrier);
    Space.ReleaseFreeze(Barrier);
    if (!TestTrue(TEXT("Capture excludes the ground-terminated round but keeps travel, swing hits and cutting depth"),
        SpatialValue && Captured && Captured->Flights.Num()==1 && Captured->Flights[0].Travelled>0 &&
        Captured->Members[2].Weapon.Swing && Captured->Members[2].Weapon.Swing->Damaged.size()==1 &&
        Captured->Members[0].Weapon.Swing && Captured->Members[0].Weapon.Swing->Cut.UsedDepth(21,7)==3.)) return false;
    TArray<uint8> Bytes;
    if (!FCombatCheckpointValue::Encode(*Captured,Bytes)) return false;
    const auto Saved=FCombatCheckpointValue::Decode(Bytes);
    Bytes.Pop();
    if (!Saved || FCombatCheckpointValue::Decode(Bytes)) return false;
    const RestoreKey Target{81,17,19,1,20};
    auto Foreign=*Saved;
    Foreign.Run=82;
    for (auto& Member:Foreign.Members)
    {
        Member.Life.State.key.run=82;
        auto& W=Member.Weapon;
        if (W.Entity) W.Bearer.run=82;
        if (W.Swing)
        {
            W.Swing->Action.source.run=W.Swing->Cut.Action.source.run=82;
            if (W.Swing->Cut.LastCommitted) W.Swing->Cut.LastCommitted->run=82;
            for (auto& Old:W.Swing->Damaged) Old.run=82;
        }
    }
    for (auto& Flight:Foreign.Flights) Flight.Action.source.run=82;
    auto ForeignManifest=Manifest;
    ForeignManifest.barrier.run=82;
    if (!TestFalse(TEXT("An internally consistent snapshot for a different run cannot attest this target"),
        Combat.ValidateCheckpointValue(Foreign,ForeignManifest,Target))) return false;
    auto Corrupt=*Saved;
    Corrupt.Flights[0].bEnded=true;
    if (!TestTrue(TEXT("No ended projectile can become live through a corrupted snapshot"),
        !Combat.ValidateCheckpointValue(Corrupt,Manifest,Target) && Combat.ValidateCheckpointValue(*Saved,Manifest,Target)))
        return false;
    if (!RestoreCombatBindings(*this,F,*SpatialValue,*Saved,Manifest,Target)) return false;
    const auto& Sword=F.Driver->FindWeapon(F.Keys[0])->ReadWeapon();
    const auto& Club=F.Driver->FindWeapon(F.Keys[2])->ReadWeapon();
    if (!Sword.Swing || Sword.Swing->Cut.UsedDepth(21,7)!=3 || !Club.Swing || Club.Swing->Damaged.size()!=1 ||
        Club.Swing->Damaged[0].generation!=2) return false;
    // Capture serials can repeat after a process restart. The new recovery
    // generation, not a process-local counter, separates these operations.
    const CaptureBarrier Continuation{81,1,17,23,Stable,F.Now};
    const CheckpointManifest Next{Continuation,F.Root->GetSpatialRevision(),Versions,Ledger};
    if (Space.FreezeForCapture(Continuation,A)!=StepResult::Done ||
        Combat.FreezeForCapture(Continuation,B)!=StepResult::Done) return false;
    const bool bHeld=Space.CaptureCheckpointValue(Next,A).has_value() &&
        Combat.CaptureCheckpointValue(Next,B).has_value() && Combat.CaptureReadiness(Target).has_value();
    Space.ReleaseFreeze(Continuation);
    const bool bForeignRejected=!Combat.CaptureReadiness(Target);
    Combat.ReleaseFreeze(Continuation);
    if (!TestTrue(TEXT("A continuation verifies the restored binding only under a coherent shared freeze"),
        bHeld && bForeignRejected && Combat.CaptureReadiness(Target).has_value())) return false;
    return TestTrue(TEXT("Restored flight hits once, the overlapping club and executed casts are not replayed"),
        F.Step(.5f) && F.Batches.Last().Executions.IsEmpty() && !F.Vital[3]->IsAlive() &&
        F.Vital[0]->CaptureState().State.health==F.Data->PlayerHealth-F.Data->ClubDamage);
}
#endif
