#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Trees/TreeWorldFixture.h"
#include "Tests/Combat/CombatWorldFixture.h"
#include "Combat/CombatDataMapper.h"
#include "World/Trees/TreeCheckpointParticipant.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

namespace
{
// Drive a real player swing and budget through a deterministic blade sample.
// The first two narrow trunks split. The third loses its shallow opening to
// thinning while this very same swing is still active.
bool VerifyTreeSwingRecovery(FAutomationTestBase& Test)
{
    using namespace experiment::checkpoint;
    FTreeWorldFixture Wood;
    if (!Wood.Open()) return false;
    Wood.Config->RadiusCm=9.;
    FCombatWorldFixture Fight;
    FCombatEnvironmentPort Port;
    Port.CutLimitCm=Wood.Config->CutLimitCm;
    Port.PreparePrefix=[&](const FCombatEnvironmentSpan& Span)->TOptional<double>{
        if (!Span.Cut) return Span.Seconds;
        Wood.Input=Span;
        FTreeMotionSpan Motion;
        if (!Wood.Trees->PrepareMotionSpan(Span.Seconds,Span.Bodies,Motion)) return {};
        FTreeEnvironmentRequest Request;
        Request.Prefix={Span.Run,Span.Recovery,1,1,Span.Step,Span.Group,1,Wood.Now,Wood.Now+Span.Seconds};
        Request.Revision=Wood.Revision;
        if (Span.Cut->Entries.empty())
        {
            Wood.Blade(-36.,6.75);
            Wood.Input.Cut=Span.Cut;
        }
        else
        {
            auto* Thin=Wood.Find(1002);
            if (!Thin || Thin->CaptureMaterial().Wood.cuts.size()!=1) return {};
            Request.Burn.Add({Thin->CaptureMaterial().Key,.8});
            Wood.Input.Cut=nullptr;
        }
        return Wood.Trees->PrepareCutStep(Wood.Input,Motion,Request,Wood);
    };
    Port.CommitPrefix=[&](const FCombatEnvironmentSpan& Span){
        if (Span.Cut) return Wood.Commit();
        Wood.Now+=Span.Seconds;
        return true;
    };
    Port.AbortPrefix=[&](){Wood.Trees->AbortPreparedStep();};
    if (!Fight.Open({750,0,0},{900,130,0},{1200,650,0},{},MoveTemp(Port))) return false;
    const auto& Frame=*Fight.Root->GetResolvedFrame();
    Wood.Now=Fight.Now;
    Wood.Origin=Fight.Origin+FVector(-160,-40,-110);
    Wood.Next=1000;
    const FTransform Trunks[]{FTransform(Wood.Origin),FTransform(Wood.Origin+FVector(0,40,0)),
        FTransform(Wood.Origin+FVector(15,80,0))};
    if (!Test.TestTrue(TEXT("One active sword splits two trunks and grazes a third before thinning"),
        Wood.Trees->ResetForest(81,0,FCombatDataMapper::Centimeters(Frame.centerMeters),Frame.radiusMeters*100.,
            *Wood.Config,Trunks,[&](){return Wood.Next++;},nullptr) && Wood.Trees->BindDriver(1,1) &&
        Fight.Queue(EPlayerAttack::Horizontal) && Fight.Step(.005f) && Fight.Step(.005f) && Fight.Step(.005f) &&
        Wood.Find(1003) && Wood.Find(1004) && Wood.Find(1002) && Wood.Find(1002)->CaptureMaterial().Wood.cuts.empty()))
        return false;

    auto& Space=Fight.Root->GetCheckpointParticipant();
    auto& Combat=Fight.Driver->GetCheckpointParticipant();
    auto& Trees=Wood.Trees->GetCheckpointParticipant();
    const CaptureBarrier Barrier{81,0,17,18,uint64(Fight.Batches.Num()),Fight.Now};
    const DomainVersion Versions[]{Space.GetVersion(),Combat.GetVersion(),Trees.GetVersion()};
    std::vector<EntityVersion> Ledger;
    for (const auto& K:Fight.Keys) Ledger.push_back({K.Entity,1,EntityState::Present,true});
    for (uint64 Id=20;Id<=26;++Id) if (Id!=21) Ledger.push_back({Id,1,EntityState::Present,true});
    for (uint64 Id=1000;Id<=1004;++Id) Ledger.push_back({Id,1,EntityState::Present,Id<1003});
    const CheckpointManifest Manifest{Barrier,Fight.Root->GetSpatialRevision(),Versions,Ledger};
    FreezeProof A,B,C;
    if (!Test.TestTrue(TEXT("Active blade and split wood freeze at the same barrier"),
        Space.FreezeForCapture(Barrier,A)==StepResult::Done && Combat.FreezeForCapture(Barrier,B)==StepResult::Done &&
        Trees.FreezeForCapture(Barrier,C)==StepResult::Done)) return false;
    const auto Map=Space.CaptureCheckpointValue(Manifest,A);
    const auto Actors=Combat.CaptureCheckpointValue(Manifest,B);
    const auto Forest=Trees.CaptureCheckpointValue(Manifest,C);
    Trees.ReleaseFreeze(Barrier);
    Combat.ReleaseFreeze(Barrier);
    Space.ReleaseFreeze(Barrier);
    FCheckpointEnvelope Save;
    Save.Session.state.phase=experiment::ExperimentPhase::Rescue;
    Save.Session.lastSettledBatch=Barrier.stableBatch;
    Save.Barrier=Barrier;
    Save.SpatialRevision=Manifest.spatialRevision;
    Save.Domains={{Versions[1],{}},{Versions[2],{}}};
    auto& CombatBytes=Save.Domains[0].Data;
    auto& TreeBytes=Save.Domains[1].Data;
    if (!Test.TestTrue(TEXT("Encode both domains from the live shared cut"),
        Map && Actors && Forest && FCombatCheckpointValue::Encode(*Actors,CombatBytes) &&
        FTreeCheckpointValue::Encode(*Forest,TreeBytes))) return false;
    const auto Saved=FCombatCheckpointValue::Decode(CombatBytes);
    const auto Restored=FTreeCheckpointValue::Decode(TreeBytes);
    const RestoreKey Target{81,17,19,1,20};
    FCheckpointWorldInventory Inventory;
    if (!Test.TestTrue(TEXT("Spent depth survives both shared cut faces and a vanished opening"),
        Saved && Restored && Combat.ValidateCheckpointValue(*Saved,Manifest,Target) &&
        Trees.ValidateCheckpointValue(*Restored,Manifest,Target) && Saved->Members[0].Weapon.Swing &&
        Trees.AppendInventory(Save.Session.state.phase,&Save,Inventory) && Inventory.Entities.Num()==5)) return false;
    const auto& Paid=Saved->Members[0].Weapon.Swing->Cut;
    if (!Test.TestTrue(TEXT("One debit per original cut, including the thinned trunk"),
        Paid.LastCommitted && Paid.Entries.size()==3 && Paid.Entries[0].Lineage==1000 &&
        Paid.Entries[1].Lineage==1001 && Paid.Entries[2].Lineage==1002 &&
        FMath::IsNearlyEqual(Paid.Entries[0].UsedCm,15.75,1.e-6) &&
        FMath::IsNearlyEqual(Paid.Entries[1].UsedCm,15.75,1.e-6) &&
        FMath::IsNearlyEqual(Paid.Entries[2].UsedCm,.75,1.e-6))) return false;

    auto Foreign=*Saved;
    auto& Charges=Foreign.Members[0].Weapon.Swing->Cut.Entries;
    std::swap(Charges[0].CutId,Charges[1].CutId);
    FCheckpointWorldInventory Rejected;
    if (!Test.TestTrue(TEXT("Swapped live cut IDs pass local validation but fail forest preflight without publication"),
        Combat.ValidateCheckpointValue(Foreign,Manifest,Target) && FCombatCheckpointValue::Encode(Foreign,CombatBytes) &&
        !Trees.AppendInventory(Save.Session.state.phase,&Save,Rejected) && Rejected.Entities.IsEmpty() &&
        Rejected.Domains.IsEmpty())) return false;

    Foreign=*Saved;
    Foreign.Members[0].Weapon.Swing->Cut.Entries.push_back({1000,Paid.Entries[2].CutId,.1});
    if (!Test.TestTrue(TEXT("Even a vanished opening cannot be claimed by two different lineages"),
        Combat.ValidateCheckpointValue(Foreign,Manifest,Target) && FCombatCheckpointValue::Encode(Foreign,CombatBytes) &&
        !Trees.AppendInventory(Save.Session.state.phase,&Save,Rejected))) return false;

    if (!Test.TestTrue(TEXT("Restore the same material and weapon snapshots into a new generation"),
        Combat.CancelAndDrain(Target)==StepResult::Done && Trees.CancelAndDrain(Target)==StepResult::Done &&
        Space.CancelAndDrain(Target)==StepResult::Done && Space.RestoreCheckpointValue(*Map,Manifest,Target)==StepResult::Done &&
        Trees.RestoreCheckpointValue(*Restored,Manifest,Target)==StepResult::Done &&
        Combat.RestoreCheckpointValue(*Saved,Manifest,Target)==StepResult::Done &&
        Space.RebuildBindings(Target)==StepResult::Done && Trees.RebuildBindings(Target)==StepResult::Done))
        return false;
    Fight.Driver->StopRun();
    auto* Config=Fight.Hero->GetPlayerConfig();
    FCombatWorldBindings Bind;
    Bind.SwordEntity=20;
    Bind.Gameplay=[](){return true;};
    Bind.Clock=[&](){return std::optional{experiment::ExperimentMoment{Fight.Now,Fight.Now}};};
    Bind.ReserveProjectile=[&](){return ++Fight.NextEntity;};
    Bind.CommitBatch=[&](const FCombatBatch& Batch){Fight.Batches.Add(Batch);return true;};
    Bind.Environment.CutLimitCm=Wood.Trees->GetCutLimitCm();
    for (int32 I=0;I<Fight.Keys.Num();++I)
    {
        auto& K=Fight.Keys[I];
        ++K.BindingRevision;
        ++K.RecoveryGeneration;
        if (!I)
        {
            Bind.PlayerKey=K;
            if (!Config || !Fight.Hero->ResetForRun(K,*Fight.Root,*Config,[]{return true;},[&]{return Fight.Now;}))
                return false;
        }
        else Bind.Participants.Add({K,Fight.Characters[I],I==1 ? uint64(0) : uint64(I+20)});
        if (!Fight.Vital[I]->ResetForRun(K,Saved->Members[I].Life.State.role,*Fight.Data)) return false;
    }
    if (!Test.TestTrue(TEXT("Repeated restore steps do not duplicate logs or debit the sword again"),
        Fight.Driver->BindRun(*Fight.Hero,*Fight.Root,*Fight.Data,MoveTemp(Bind)) &&
        Combat.RebuildBindings(Target)==StepResult::Done && Trees.RebuildBindings(Target)==StepResult::Done &&
        Combat.RebuildBindings(Target)==StepResult::Done && Combat.CaptureReadiness(Target).has_value() &&
        Trees.CaptureReadiness(Target).has_value() && Wood.Trees->GetNextTreeEntity()==1005)) return false;
    const auto* Sword=Fight.Driver->FindWeapon(Fight.Keys[0]);
    if (!Sword || !Sword->ReadWeapon().Swing) return false;
    const auto& Current=Sword->ReadWeapon().Swing->Cut;
    if (Current.Revision!=Paid.Revision || Current.LastCommitted!=Paid.LastCommitted ||
        Current.Entries.size()!=Paid.Entries.size()) return false;
    for (const auto& Charge:Paid.Entries)
    {
        if (Current.UsedDepth(Charge.Lineage,Charge.CutId)!=Charge.UsedCm) return false;
        if (Charge.Lineage==1002) continue;
        for (const auto Id:{Charge.Lineage,Charge.Lineage+3})
        {
            const auto* Tree=Wood.Find(Id);
            if (!Tree || Tree->CaptureMaterial().Wood.lineage!=Charge.Lineage ||
                Tree->CaptureMaterial().Wood.cuts.size()!=1 ||
                Tree->CaptureMaterial().Wood.cuts.front().id!=Charge.CutId) return false;
        }
    }
    using namespace experiment::material;
    const auto& Entry=Paid.Entries[0];
    const auto& Action=Current.Action;
    const CutBudgetDelta Debit{Action.source.entity,Action.source.generation,Action.serial,Current.Revision,
        Entry.Lineage,Entry.CutId,.1};
    MaterialTransfer Replay{{*Paid.LastCommitted,1},1,{},std::span<const CutBudgetDelta>(&Debit,1),{}};
    const bool bRejected=!Current.ValidateCutBudget(Replay);
    Replay.key.prefix.recoveryGeneration=Target.recoveryGeneration;
    ++Replay.key.prefix.stepSerial;
    return Test.TestTrue(TEXT("Reject the saved prefix even at the new weapon revision, allow a distinct prefix"),
        bRejected && Current.ValidateCutBudget(Replay));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeRecoveryCheck,"UEgame.B08.World.Recovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FTreeRecoveryCheck::RunTest(const FString&)
{
    using namespace experiment::checkpoint;
    if (!VerifyTreeSwingRecovery(*this)) return false;
    FTreeWorldFixture F;
    if (!TestTrue(TEXT("Created derived log, caps, lineage and active fall"),F.Open() && F.Fell())) return false;
    auto& Owner=F.Trees->GetCheckpointParticipant();
    const CaptureBarrier Barrier{17,0,5,6,7,F.Now};
    FreezeProof Proof;
    const DomainVersion Version[]{Owner.GetVersion()};
    const EntityVersion Entities[]{{1000,1,EntityState::Present,true},{1001,1,EntityState::Present,false}};
    const CheckpointManifest Manifest{Barrier,1,Version,Entities};
    const RestoreKey Target{17,5,8,1,10};
    if (!TestTrue(TEXT("Freeze closes the wood driver"),Owner.FreezeForCapture(Barrier,Proof)==StepResult::Done &&
        !F.Prepare().IsSet())) return false;
    const auto Captured=Owner.CaptureCheckpointValue(Manifest,Proof);
    Owner.ReleaseFreeze(Barrier);
    TestTrue(TEXT("Release does not flush events from before the freeze"),F.ReadAudio().Events.IsEmpty());
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Captured all cut geometry in the B12 payload"),
        Captured && FTreeCheckpointValue::Encode(*Captured,Bytes))) return false;
    auto Restored=FTreeCheckpointValue::Decode(Bytes);
    Bytes.Pop();
    if (!TestTrue(TEXT("Truncated payload fails before any destruction"),
        Restored && !FTreeCheckpointValue::Decode(Bytes) && Owner.ValidateCheckpointValue(*Restored,Manifest,Target)))
        return false;
    auto Corrupt=*Restored;
    Corrupt.Trees[1].State.RegionIds[0]=Corrupt.Trees[0].State.RegionIds[0];
    TestFalse(TEXT("Duplicate partition cannot alias two bindings"),
        Owner.ValidateCheckpointValue(Corrupt,Manifest,Target));
    Corrupt=*Restored;
    Corrupt.Trees[0].Pose.AddToTranslation(FVector(12,0,0));
    TestFalse(TEXT("A modified save cannot move the fixed stump off its registered site"),
        Owner.ValidateCheckpointValue(Corrupt,Manifest,Target));
    Corrupt=*Restored;
    auto Duplicate=Corrupt.Trees[1];
    Duplicate.State.Key.entity=1002;
    for (auto& Id:Duplicate.State.RegionIds) Id=++Corrupt.LastRegion;
    Corrupt.Trees.Add(MoveTemp(Duplicate));
    const EntityVersion Extra[]{Entities[0],Entities[1],{1002,1,EntityState::Present,false}};
    TestFalse(TEXT("Disjoint entity and region IDs cannot duplicate a material interval"),
        Owner.ValidateCheckpointValue(Corrupt,{Barrier,1,Version,Extra},Target));
    if (!TestTrue(TEXT("Rebuilt both actual collision bodies from the checkpoint after retiring the log"),
        F.Trees->RetireLogs() && !F.Find(1001) && Owner.CancelAndDrain(Target)==StepResult::Done &&
        Owner.RestoreCheckpointValue(*Restored,Manifest,Target)==StepResult::Done &&
        Owner.RebuildBindings(Target)==StepResult::Done && F.Find(1001))) return false;
    const auto Ready=Owner.CaptureReadiness(Target);
    FCheckpointWorldInventory Inventory;
    const CaptureBarrier Continued{17,1,12,13,8,F.Now};
    FreezeProof ContinuedProof;
    TestTrue(TEXT("B12 may confirm live bindings while the continuation checkpoint is still frozen"),
        Owner.FreezeForCapture(Continued,ContinuedProof)==StepResult::Done &&
        Owner.AppendInventory(experiment::ExperimentPhase::Rescue,nullptr,Inventory) && Inventory.Entities.Num()==2 &&
        Owner.CaptureReadiness(Target).has_value() && F.Trees->GetNextTreeEntity()==1002);
    Owner.ReleaseFreeze(Continued);
    const auto* Log=F.Find(1001);
    TestTrue(TEXT("Live pose, old opening and physical shape were independently verified"),Ready &&
        MatchesReadiness(*Ready,Target,Version[0],Owner.GetRebuildSerial()) &&
        Log->Motion()->CaptureMotion().Mode==ETreeMotion::Fall &&
        Log->CaptureMaterial().Wood.lineage==1000 && !Log->CaptureMaterial().Wood.cuts.empty() &&
        Log->CaptureMaterial().Wood.cuts[0].id==F.Find()->CaptureMaterial().Wood.cuts[0].id);
    TestTrue(TEXT("Retired recovery generation cannot move the restored log"),!F.Prepare().IsSet());
    F.Input.Recovery=1;
    const auto Resumed=F.ReadAudio({17,1,1});
    TestTrue(TEXT("Recovery registers the current source without replaying historical cuts"),
        Resumed.Sources.Num()==1 && Resumed.Events.IsEmpty() && F.ReadAudio().Sources.IsEmpty());
    TestTrue(TEXT("A fresh world driver can move the recovered wood"),F.Advance());
    return true;
}
#endif
