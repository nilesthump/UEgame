#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Trees/TreeWorldFixture.h"
#include "World/Trees/TreeCheckpointParticipant.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeRecoveryCheck,"UEgame.B08.World.Recovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FTreeRecoveryCheck::RunTest(const FString&)
{
    using namespace experiment::checkpoint;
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
