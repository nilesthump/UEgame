#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Misc/AutomationTest.h"
#include "Algo/Count.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Persistence/ExperimentCheckpointStore.h"
#include "Persistence/ExperimentSnapshotCodec.h"
#include "Persistence/ExperimentLogWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointCodecChecks, "UEgame.B12.Checkpoint.BundleAndExport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCheckpointCodecChecks::RunTest(const FString&)
{
    using namespace experiment;
    using namespace experiment::checkpoint;
    const FString Root = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir()) /
        TEXT("B12") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    uint64 Run{}, Other{};
    FExperimentCheckpointStore Store, OtherStore;
    if (!TestTrue(TEXT("Reserve two independent run directories"), Store.ReserveNewRun(Root,Run) &&
        OtherStore.ReserveNewRun(Root,Other) && Run && Run != Other)) return false;
    ExperimentSession Session(Run);
    if (!Session.NotifyWorldReady({Run,{1,2}})) return false;
    FCheckpointEnvelope V;
    auto Cut = Session.CaptureCheckpoint({Run,0,1});
    if (!Cut) return false;
    V.CommitId = FGuid::NewGuid();
    V.Session = *Cut;
    V.Barrier = {Run,0,1,1,0,1};
    V.BranchClock = {1,2};
    V.SpatialRevision = 7;
    V.Domains.Add({{Domain::Spherical,1,2,3},{7,8,9}});
    V.Entities.Add({3,0,EntityState::Present,true});
    V.Diagnostics.Add(TEXT("重试"));
    TArray<uint8> Bytes, Reencoded;
    FCheckpointEnvelope Decoded;
    if (!TestTrue(TEXT("Round trip the stable cut including UTF8 diagnostics"),
        FExperimentSnapshotCodec::EncodeBundle(V,Bytes) && FExperimentSnapshotCodec::DecodeAndValidate(Bytes,Decoded) &&
        FExperimentSnapshotCodec::EncodeBundle(Decoded,Reencoded) && Reencoded == Bytes &&
        Decoded.Diagnostics == V.Diagnostics)) return false;
    Reencoded.Pop();
    TestFalse(TEXT("Truncated payload is rejected"), FExperimentSnapshotCodec::DecodeAndValidate(Reencoded,Decoded));
    Reencoded = Bytes; Reencoded.Add(0);
    TestFalse(TEXT("Trailing bytes are rejected"), FExperimentSnapshotCodec::DecodeAndValidate(Reencoded,Decoded));
    V.Domains.Add(FCheckpointDomainSection{V.Domains[0]});
    TestFalse(TEXT("Duplicate domain identity is rejected"), FExperimentSnapshotCodec::EncodeBundle(V,Reencoded));
    V.Domains.Pop();
    V.Barrier.run = Other;
    TestFalse(TEXT("A foreign capture barrier is rejected"), FExperimentSnapshotCodec::EncodeBundle(V,Reencoded));
    V.Barrier.run = Run;
    ++V.Barrier.stableBatch;
    TestFalse(TEXT("The world barrier must close the same accepted batch as the session"),FExperimentSnapshotCodec::EncodeBundle(V,Reencoded));
    --V.Barrier.stableBatch;
    auto Saved = Store.Prepare(Bytes,false,{},V.CommitId);
    if (!Saved || Store.PublishOnce(*Saved) != CommitEvidence::Committed) return false;
    TOptional<FVerifiedCommittedCheckpoint> Verified;
    if (Store.LoadVerified({},Verified) != ECheckpointHistory::Verified || !Verified) return false;
    FExperimentCheckpointStore Divergent;
    auto Mismatched=V;
    Mismatched.CommitId=FGuid::NewGuid();
    if (!Divergent.AcquireRunLease(Root / TEXT("lineage-check"),Run) || !FExperimentSnapshotCodec::EncodeBundle(Mismatched,Reencoded)) return false;
    const auto Base=Divergent.Prepare(Bytes,false,{},V.CommitId);
    if (!Base || Divergent.PublishOnce(*Base)!=CommitEvidence::Committed) return false;
    const auto Fork=Divergent.Prepare(Reencoded,false,V.CommitId,Mismatched.CommitId);
    TOptional<FVerifiedCommittedCheckpoint> BadLineage;
    if (!Fork || Divergent.PublishOnce(*Fork)!=CommitEvidence::Committed ||
        Divergent.LoadVerified({},BadLineage)!=ECheckpointHistory::Verified || !BadLineage) return false;
    TestFalse(TEXT("A file-valid continuation with contradictory payload lineage cannot install"),
        FExperimentSnapshotCodec::DecodeVerified(*BadLineage,Decoded));
    auto* Writer = NewObject<UExperimentLogWriter>();
    const FString Results = Root / TEXT("Results");
    TestTrue(TEXT("A playable checkpoint cannot export"), Writer->ExportCommittedResultOnce(*Verified,FGuid::NewGuid(),Results)
        == CommitEvidence::Conflict);

    auto Effects = Session.NotifyBatchSettled({{Run,1,{3,4}},1,true},{Run,1,true,false,true,false});
    if (!Effects.accepted) return false;
    for (const auto& Effect : Effects.commands) if (!Session.TryConsumeEffect(Effect)) return false;
    Cut = Session.CaptureCheckpoint({Run,0,2});
    if (!Cut || Cut->state.phase != ExperimentPhase::Ended) return false;
    V.CommitId = FGuid::NewGuid(); V.ResultId = FGuid::NewGuid();
    V.Session = *Cut; V.Barrier = {Run,0,2,2,Cut->lastSettledBatch,3}; V.BranchClock = {3,4};
    V.LatestRecoverySource = Saved->GetCommitId();
    if (!V.RecoveryTiming.Add({},2.5) || !FExperimentSnapshotCodec::BuildResultRecord(V)) return false;
    if (!TestTrue(TEXT("Encode result and incomplete recovery timing from the actual session"),
        FExperimentSnapshotCodec::EncodeBundle(V,Bytes))) return false;
    V.CommittedResultLine[1] ^= 1;
    TestFalse(TEXT("Tampered result is rejected before publication"), FExperimentSnapshotCodec::EncodeBundle(V,Reencoded));
    V.CommittedResultLine[1] ^= 1;
    FCheckpointEnvelope Old = V;
    Old.FormatVersion = 1; Old.LatestRecoverySource.Invalidate();
    if (!FExperimentSnapshotCodec::BuildResultRecord(Old) || !FExperimentSnapshotCodec::EncodeBundle(Old,Reencoded) ||
        !FExperimentSnapshotCodec::DecodeAndValidate(Reencoded,Decoded)) return false;
    TestTrue(TEXT("The first format keeps its original committed result bytes"),
        Decoded.FormatVersion == 1 && Decoded.CommittedResultLine == Old.CommittedResultLine &&
        Decoded.CommittedResultLine != V.CommittedResultLine && !Decoded.LatestRecoverySource.IsValid());
    Old=V; Old.FormatVersion=2;
    if (!TestTrue(TEXT("A schema two terminal retains its original canonical recovery line"),
        FExperimentSnapshotCodec::BuildResultRecord(Old) && FExperimentSnapshotCodec::EncodeBundle(Old,Reencoded) &&
        FExperimentSnapshotCodec::DecodeAndValidate(Reencoded,Decoded) && Decoded.FormatVersion==2 &&
        Decoded.CommittedResultLine==Old.CommittedResultLine && Decoded.CommittedResultLine!=V.CommittedResultLine)) return false;
    ExperimentSession Aborted(Other);
    if (!Aborted.NotifyWorldReady({Other,{1,2}}) || !Aborted.EndForTechnicalFault({3,4})) return false;
    const auto Technical = Aborted.CaptureCheckpoint({Other,0,1});
    if (!Technical) return false;
    FCheckpointEnvelope Abort = V;
    Abort.Session = *Technical; Abort.Barrier = {Other,0,1,1,0,3};
    Abort.CommitId = FGuid::NewGuid(); Abort.ResultId = FGuid::NewGuid();
    Abort.RecoveryTiming = {}; Abort.LatestRecoverySource.Invalidate();
    TestTrue(TEXT("A manual technical end stays distinct from a normal gameplay result"),
        FExperimentSnapshotCodec::BuildResultRecord(Abort) && FExperimentSnapshotCodec::EncodeBundle(Abort,Reencoded) &&
        FExperimentSnapshotCodec::DecodeAndValidate(Reencoded,Decoded) &&
        Decoded.Session.state.technicallyEndedAt.has_value() && !Decoded.Session.state.rescueResult);
    Saved = Store.Prepare(Bytes,true,{},V.CommitId);
    if (!Saved || Store.PublishOnce(*Saved) != CommitEvidence::Committed ||
        Store.LoadVerified({},Verified) != ECheckpointHistory::Verified || !Verified) return false;
    if (!TestTrue(TEXT("Export and re-export the same immutable result"),
        Writer->ExportCommittedResultOnce(*Verified,V.ResultId,Results) == CommitEvidence::Committed &&
        Writer->ExportCommittedResultOnce(*Verified,V.ResultId,Results) == CommitEvidence::Committed)) return false;
    const FString File = Results / (LexToString(Run) + TEXT(".jsonl"));
    TArray<uint8> Actual;
    if (!FFileHelper::LoadFileToArray(Actual,*File)) return false;
    TestTrue(TEXT("Official file contains the exact committed UTF8 line and final newline"),
        Actual == V.CommittedResultLine && Actual.Last() == '\n' && Algo::Count(Actual,uint8('\n')) == 1);
    const TArray<uint8> Different{4,7};
    if (!FFileHelper::SaveArrayToFile(Different,*File)) return false;
    TestTrue(TEXT("Conflicting official output remains untouched"), Writer->ExportCommittedResultOnce(*Verified,V.ResultId,Results)
        == CommitEvidence::Conflict && FFileHelper::LoadFileToArray(Actual,*File) && Actual == Different);
    Store.ReleaseRunLease();
    TArray<FCheckpointRunEntry> Inventory;
    TestTrue(TEXT("Startup selection distinguishes verified finished runs from another live writer"),
        FExperimentCheckpointStore::DiscoverRuns(Root,Inventory) &&
        Inventory.ContainsByPredicate([&](const auto& I){return I.Run == Run && I.History == ECheckpointHistory::Verified && I.bTerminal;}) &&
        Inventory.ContainsByPredicate([&](const auto& I){return I.Run == Other && I.History == ECheckpointHistory::Indeterminate;}));
    AddInfo(TEXT("Isolated run and export data: ") + Root);
    return true;
}
#endif
