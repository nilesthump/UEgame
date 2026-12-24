#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Windows/WindowsHWrapper.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Persistence/ExperimentCheckpointConfig.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"

namespace
{
TArray<FString> FindManifests(const FString& Directory)
{
    TArray<FString> Files;
    IFileManager::Get().FindFilesRecursive(Files,*Directory,TEXT("commit.json"),true,false);
    return Files;
}
HANDLE LockManifest(const FString& Path)
{
    const FString Native=FPlatformFileManager::Get().GetPlatformFile().ConvertToAbsolutePathForExternalAppForRead(*Path);
    return ::CreateFileW(*Native,GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
}
bool StaysSealedWhileMissing(const FString& Path,UExperimentRecoveryCoordinator& Recovery,TFunctionRef<void()> Pump)
{
    auto& Files=FPlatformFileManager::Get().GetPlatformFile();
    const FString Held=Path+TEXT(".temporarily-held");
    const FGuid Pending=Recovery.GetPendingEndingCommitId();
    if (!Files.MoveFile(*Held,*Path)) return false;
    Pump();
    const bool Closed=Recovery.GetState()==EExperimentRecoveryState::RecoveryPaused &&
        !Recovery.RequestRecovery() && !Recovery.RequestTechnicalEnd() && !Recovery.AllowsGameplay() &&
        !Recovery.CanBeginNewRun() && Recovery.GetPendingEndingCommitId()==Pending;
    return Files.MoveFile(*Path,*Held) && Closed;
}

bool VerifyContinuationFailure(FAutomationTestBase& Test,UExperimentSubsystem& Host,AExperimentWorldDirector& Director,
    uint64 Run,const FString& Runs,TFunctionRef<bool(EExperimentRecoveryState)> PumpTo)
{
    using State=EExperimentRecoveryState;
    using Purpose=experiment::checkpoint::CommitPurpose;
    auto* Recovery=Host.GetRecoveryCoordinator();
    auto* Spatial=Director.GetSpatialRoot();
    if (!Test.TestTrue(TEXT("Start a separate rescue with a complete baseline in the isolated world"),
        Recovery && Spatial && PumpTo(State::Idle) && Host.NotifyBootstrapReady(&Director,Run) &&
        Recovery->RequestCheckpoint() && PumpTo(State::Commit))) return false;
    const FString RunPath=Runs / LexToString(Run);
    const FString Checkpoints=RunPath / TEXT("Checkpoints");
    const auto Directory=[&](FGuid Id){return Checkpoints / Id.ToString(EGuidFormats::Digits);};
    const FGuid SourceId=Recovery->PendingCheckpointForTest();
    const FGuid SourceCommit=Recovery->PendingCommitForTest();
    const FString Manifest=Directory(SourceId) / TEXT("commit.json");
    const FString Bundle=Directory(SourceId) / TEXT("bundle.bin");
    TArray<uint8> OriginalManifest,OriginalBundle;
    if (!Test.TestTrue(TEXT("The playable rescue head is durable and admits movement"),
        SourceId.IsValid() && SourceCommit.IsValid() && PumpTo(State::Idle) && Spatial->CanDriveMovement(Run,0) &&
        FindManifests(Checkpoints).Num()==2 && FFileHelper::LoadFileToArray(OriginalManifest,*Manifest) &&
        FFileHelper::LoadFileToArray(OriginalBundle,*Bundle))) return false;
    auto SourceIntact=[&](int32 ExpectedCount)
    {
        TArray<uint8> Receipt,Payload;
        return FindManifests(Checkpoints).Num()==ExpectedCount &&
            FFileHelper::LoadFileToArray(Receipt,*Manifest) && Receipt==OriginalManifest &&
            FFileHelper::LoadFileToArray(Payload,*Bundle) && Payload==OriginalBundle;
    };
    // Block only each new directory. The store can still read every earlier commitment.
    const TArray<uint8> Marker{12,4,1};
    auto Exhaust=[&](Purpose Why)
    {
        const auto Id=Recovery->PendingCheckpointForTest(Why);
        const auto Commit=Recovery->PendingCommitForTest();
        const auto Serial=Spatial->GetCheckpointParticipant().GetCaptureSerial();
        if (!Id.IsValid() || !Commit.IsValid() || Commit==SourceCommit ||
            !FFileHelper::SaveArrayToFile(Marker,*Directory(Id),&IFileManager::Get(),FILEWRITE_NoReplaceExisting))
            return false;
        for (int32 Attempt=0;Attempt<4;++Attempt)
        {
            if (Recovery->PendingCheckpointForTest(Why)!=Id || Recovery->PendingCommitForTest()!=Commit ||
                Spatial->GetCheckpointParticipant().GetCaptureSerial()!=Serial || Host.AllowsGameplay()) return false;
            Host.PumpCheckpoint(&Director);
        }
        return SourceIntact(2);
    };
    if (!Recovery->RequestCheckpoint() || !PumpTo(State::Commit)) return false;
    const auto Ordinary=Recovery->PendingCheckpointForTest();
    if (!Test.TestTrue(TEXT("Four failed ordinary writes start exactly one automatic restore"),
        Exhaust(Purpose::Checkpoint) && Recovery->GetState()==State::Restore && Recovery->GetCoverGeneration()==1 &&
        !Host.AllowsGameplay() && PumpTo(State::Commit) && Host.View()->recoveryGeneration==1)) return false;
    const auto Failed=Recovery->PendingCheckpointForTest(Purpose::RecoveryContinuation);
    const auto FailedCommit=Recovery->PendingCommitForTest();
    const auto FrozenSerial=Spatial->GetCheckpointParticipant().GetCaptureSerial();
    auto& Files=FPlatformFileManager::Get().GetPlatformFile();
    auto StaysPaused=[&]()
    {
        const auto View=Host.View();
        return View && View->runId==Run && View->recoveryGeneration==1 &&
            Recovery->GetState()==State::RecoveryPaused && Recovery->GetCoverGeneration()==1 &&
            !Host.AllowsGameplay() && !Recovery->CanBeginNewRun() && !Spatial->CanDriveMovement(Run,1) &&
            Spatial->GetCheckpointParticipant().GetCaptureSerial()==FrozenSerial &&
            Files.DirectoryExists(*(RunPath / TEXT("RecoveryGenerations/1"))) &&
            !Files.DirectoryExists(*(RunPath / TEXT("RecoveryGenerations/2")));
    };
    if (!Test.TestTrue(TEXT("Four failed continuation writes pause the restored generation without another rollback"),
        Failed!=Ordinary && Exhaust(Purpose::RecoveryContinuation) && StaysPaused())) return false;
    for (int32 I=0;I<12;++I)
    {
        Host.PumpCheckpoint(&Director);
        if (!Test.TestTrue(TEXT("A paused incident cannot recapture, reserve another generation or allow movement"),
            StaysPaused())) return false;
    }
    for (const auto& Id:{Ordinary,Failed})
    {
        TArray<uint8> Bytes;
        const auto Path=Directory(Id);
        if (!Test.TestTrue(TEXT("Repair removes only the two intact test obstructions"),
            FFileHelper::LoadFileToArray(Bytes,*Path) && Bytes==Marker && IFileManager::Get().Delete(*Path))) return false;
    }
    Host.PumpCheckpoint(&Director);
    if (!Test.TestTrue(TEXT("Storage repair alone cannot resume the incident or replace the rescue head"),
        StaysPaused() && SourceIntact(2) && !Recovery->RequestCheckpoint())) return false;
    if (!Test.TestTrue(TEXT("Explicit recovery captures the same installed generation for a fresh continuation"),
        Recovery->RequestRecovery() && Recovery->GetState()==State::Capture && PumpTo(State::Commit) &&
        Host.View()->recoveryGeneration==1 && !Host.AllowsGameplay())) return false;
    const auto Replacement=Recovery->PendingCheckpointForTest(Purpose::RecoveryContinuation);
    const auto NewCommit=Recovery->PendingCommitForTest();
    if (!Test.TestTrue(TEXT("The retry replaces both the exhausted directory and commit IDs"),
        Replacement.IsValid() && Replacement!=Failed && NewCommit.IsValid() && NewCommit!=FailedCommit)) return false;
    Host.PumpCheckpoint(&Director);
    if (!Test.TestTrue(TEXT("The new continuation reaches disk before verification and cannot yet open movement"),
        Recovery->GetState()==State::Commit && SourceIntact(3) && !Host.AllowsGameplay() &&
        !Spatial->CanDriveMovement(Run,1))) return false;
    Host.PumpCheckpoint(&Director);
    if (!Test.TestTrue(TEXT("Only a verified continuation can activate the same branch"),
        Recovery->GetState()==State::Activate && !Host.AllowsGameplay() && !Spatial->CanDriveMovement(Run,1) &&
        PumpTo(State::Idle) && Host.AllowsGameplay() && Host.View()->recoveryGeneration==1 &&
        Spatial->CanDriveMovement(Run,1) && !Spatial->CanDriveMovement(Run,0))) return false;

    Host.UnbindWorld(&Director);
    FExperimentCheckpointStore Audit;
    TOptional<FVerifiedCommittedCheckpoint> Head;
    FCheckpointEnvelope Continued;
    if (!Test.TestTrue(TEXT("A fresh lease verifies one continuation from the original playable head"),
        Audit.AcquireExistingRunLease(Runs,Run) && Audit.LoadVerified({},Head)==ECheckpointHistory::Verified &&
        Head && Head->Get().GetSerial()==3 && Head->Get().GetCheckpointId()==Replacement &&
        Head->Get().GetCommitId()==NewCommit && Head->Get().GetParent()==SourceCommit &&
        Head->Get().GetRecoverySource()==SourceCommit && FExperimentSnapshotCodec::DecodeVerified(*Head,Continued) &&
        Continued.LatestRecoverySource==SourceCommit && Continued.RecoveryTiming.recoveries==1 &&
        Continued.Session.source.generation==1 && Continued.Session.state.phase==experiment::ExperimentPhase::Rescue))
        return false;
    Test.AddInfo(FString::Printf(TEXT("Run %llu paused after 4 checkpoint and 4 continuation failures. ")
        TEXT("Explicit recovery activated generation %llu with verified commit serial %llu."),
        Run,Continued.Session.source.generation,Head->Get().GetSerial()));
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointLifecycle,"UEgame.B12.Checkpoint.Lifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCheckpointLifecycle::RunTest(const FString&)
{
    using namespace experiment;
    using State = EExperimentRecoveryState;
    const FString Root = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir()) /
        TEXT("B12") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
    Instance->InitializeStandalone();
    UWorld* World = Instance->GetWorld();
    auto* Adapter = Instance->GetSubsystem<UExperimentSubsystem>();
    auto* Director = World->SpawnActor<AExperimentWorldDirector>();
    ON_SCOPE_EXIT
    {
        Adapter->UnbindWorld(Director);
        Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
    };
    const uint64 Run = Adapter->BindPersistentWorld(Director,Root,0);
    auto* Coordinator = Adapter->GetRecoveryCoordinator();
    if (!TestTrue(TEXT("Isolated persistent binding owns its real spatial root"),Run && Coordinator &&
        Director->GetSpatialRoot() && Director->GetSpatialRoot()->GetResolvedFrame())) return false;
    auto PumpTo = [&](State Wanted)
    {
        for (int I=0; I<100 && Coordinator->GetState()!=Wanted; ++I)
        {
            Adapter->PumpCheckpoint(Director);
            if (Coordinator->GetState()==State::RecoveryPaused || Coordinator->GetState()==State::ExportPaused) break;
        }
        if (Coordinator->GetState()!=Wanted) AddInfo(Coordinator->GetLastDiagnostic());
        return Coordinator->GetState()==Wanted;
    };
    if (!TestTrue(TEXT("The baseline closes gameplay until a real complete commit"),
        !Coordinator->AllowsGameplay() && !Coordinator->RequestNewRun() && PumpTo(State::Idle) &&
        Coordinator->HasInitialBaseline() && Coordinator->AllowsGameplay())) return false;
    auto* Audio = Director->GetWorldAudio();
    auto* Config = LoadObject<UExperimentAudioConfig>(nullptr,TEXT("/Game/UEgame/Audio/Runtime/DA_ExperimentAudio.DA_ExperimentAudio"));
    const FWorldAudioBinding EpochTwo{Run,2,0};
    const FWorldAudioSource Source{12,1,Director->GetRootComponent()};
    if (!TestTrue(TEXT("Real world assembly starts rescue and binds a different logical environment epoch"),
        Adapter->NotifyBootstrapReady(Director,Run) && Audio->Bind(EpochTwo,Config,Adapter->GetAudioSettings()) &&
        Coordinator->RequestCheckpoint())) return false;
    if (!TestTrue(TEXT("A frozen ordinary save cannot register a new world sound source"),
        PumpTo(State::Commit) && !Audio->RegisterSource(EpochTwo,Source))) return false;
    if (!TestTrue(TEXT("Successful ordinary saving restores sound source admission"),
        PumpTo(State::Idle) && Audio->RegisterSource(EpochTwo,Source))) return false;
    Adapter->UnbindWorld(Director);
    FExperimentCheckpointStore Audit;
    TOptional<FVerifiedCommittedCheckpoint> Point;
    if (!Audit.AcquireExistingRunLease(Root/TEXT("Runs"),Run) ||
        Audit.LoadVerified({},Point)!=ECheckpointHistory::Verified || !Point) return false;
    const FGuid Playable = Point->Get().GetCommitId();
    FCheckpointEnvelope V;
    if (!TestTrue(TEXT("On-disk playable cut includes the root's immutable world data"),
        FExperimentSnapshotCodec::DecodeVerified(*Point,V) && V.Session.state.phase==ExperimentPhase::Rescue &&
        V.Domains.ContainsByPredicate([](const auto& D){return D.Version.domain==checkpoint::Domain::Spherical && !D.Data.IsEmpty();}))) return false;
    Audit.ReleaseRunLease();
    Director = World->SpawnActor<AExperimentWorldDirector>();
    if (Adapter->BindPersistentWorld(Director,Root,Run)!=Run) return false;
    Coordinator=Adapter->GetRecoveryCoordinator();
    if (!Coordinator->RequestRecovery() || !PumpTo(State::Restore)) return false;
    Adapter->PumpCheckpoint(Director);
    if (!TestTrue(TEXT("The first restore installed its generation without committing or activating a continuation"),
        Adapter->View()->recoveryGeneration==1 && Coordinator->GetState()==State::Restore &&
        !Coordinator->AllowsGameplay())) return false;
    Adapter->UnbindWorld(Director);
    Director = World->SpawnActor<AExperimentWorldDirector>();
    if (Adapter->BindPersistentWorld(Director,Root,Run)!=Run) return false;
    Coordinator=Adapter->GetRecoveryCoordinator();
    if (!TestTrue(TEXT("A fresh binding can reopen the same playable head"),Coordinator->RequestRecovery())) return false;
    Audio=Director->GetWorldAudio();
    const FWorldAudioBinding RestoredBinding{Run,2,2};
    if (!TestTrue(TEXT("Restored owners are ready one tick before the continuation freeze"),
        PumpTo(State::Capture) && Audio->IsCheckpointMediaFrozen(RestoredBinding))) return false;
    Audio->ResumeMedia(RestoredBinding);
    Adapter->PumpCheckpoint(Director);
    if (!TestTrue(TEXT("A lost media gate must pause before a new freeze can hide the drift"),
        Coordinator->GetState()==State::RecoveryPaused && !Coordinator->AllowsGameplay() &&
        !Audio->IsCheckpointMediaFrozen(RestoredBinding) && !Coordinator->RequestRecovery())) return false;
    Audio->FreezeMedia(RestoredBinding);
    if (!TestTrue(TEXT("Repair admits a retry of the same continuation without reinstalling the world"),
        Coordinator->RequestRecovery() && Coordinator->GetState()==State::Capture &&
        Adapter->View()->recoveryGeneration==2)) return false;
    if (!TestTrue(TEXT("Before activation the real audio owner has rebuilt the saved epoch on its new branch"),
        PumpTo(State::Activate) && Audio->GetCheckpointBinding()==RestoredBinding)) return false;
    const uint64 RestoredSerial=Audio->GetCheckpointBindingSerial();
    if (!TestTrue(TEXT("Explicit resume installs, rebuilds, commits a continuation, then activates"),
        PumpTo(State::Idle) && Coordinator->AllowsGameplay() && Adapter->View()->recoveryGeneration==2 &&
        Adapter->View()->phase==ExperimentPhase::Rescue && !Adapter->CaptureSession(Director,{Run,0,99}) &&
        !Adapter->CaptureSession(Director,{Run,1,99}) &&
        RestoredSerial && Audio->GetCheckpointBinding()==RestoredBinding &&
        Audio->GetCheckpointBindingSerial()==RestoredSerial)) return false;
    FExperimentCheckpointStore Foreign;
    TArray<uint8> SameBytes;
    if (!Foreign.AcquireRunLease(Root/TEXT("OtherCatalog"),Run) || !FExperimentSnapshotCodec::EncodeBundle(V,SameBytes)) return false;
    const auto Copy = Foreign.Prepare(MoveTemp(SameBytes),false,{},V.CommitId);
    if (!Copy || Foreign.PublishOnce(*Copy)!=checkpoint::CommitEvidence::Committed) return false;
    TestFalse(TEXT("An identical verified payload from a different run lease cannot replace the active session"),
        Adapter->InstallVerifiedSessionRestore(Director,Foreign,V.CommitId,{V.Session.source,3,99}));
    const auto Clock = Adapter->SampleBranchClock();
    if (!Clock) return false;
    // This controlled encounter receipt exercises a real Session decision and
    // the production persistence path; game-world combat belongs to its owner.
    auto End = Adapter->SubmitWorldReceipt(Director,StableEncounterReceipt{{{Run,1,*Clock,2},1,true},
        {Run,1,true,false,true,false,2}});
    if (!End.accepted) return false;
    for (const auto& E : End.commands)
        if (!TestTrue(TEXT("The bound director actually executes each terminal effect"),Adapter->DispatchWorldEffect(Director,E))) return false;
    if (!TestTrue(TEXT("StopRun closes world audio admission and preserves its logical binding for the terminal cut"),
        Audio->GetCheckpointBinding()==RestoredBinding && Audio->IsCheckpointMediaFrozen(RestoredBinding) &&
        !Audio->RegisterSource(RestoredBinding,{25,1,Director->GetRootComponent()}) && !Coordinator->CanBeginNewRun())) return false;
    const FString Results=Root / TEXT("Results");
    const TArray<uint8> Obstruction{17,23,5};
    const FString Checkpoints=Root / TEXT("Runs") / LexToString(Run) / TEXT("Checkpoints");
    const auto Before=FindManifests(Checkpoints);
    if (!FFileHelper::SaveArrayToFile(Obstruction,*Results) || !PumpTo(State::Commit)) return false;
    const FGuid Ending=Coordinator->GetPendingEndingCommitId();
    Adapter->PumpCheckpoint(Director);
    auto Added=FindManifests(Checkpoints);
    Added.RemoveAll([&](const FString& Path){return Before.Contains(Path);});
    if (!TestTrue(TEXT("Exactly one normal ending is published before its acknowledgement"),
        Ending.IsValid() && Added.Num()==1 && Coordinator->GetState()==State::Commit)) return false;
    {
        const HANDLE Locked=LockManifest(Added[0]);
        if (Locked==INVALID_HANDLE_VALUE) return false;
        ON_SCOPE_EXIT { ::CloseHandle(Locked); };
        Adapter->PumpCheckpoint(Director);
        if (!TestTrue(TEXT("An uncertain normal ending refuses both rollback and a technical replacement"),
            Coordinator->GetState()==State::RecoveryPaused && !Coordinator->RequestRecovery() &&
            !Coordinator->RequestTechnicalEnd() && !Coordinator->AllowsGameplay() && !Coordinator->CanBeginNewRun() &&
            Coordinator->GetPendingEndingCommitId()==Ending)) return false;
    }
    if (!TestTrue(TEXT("A missing acknowledged ending never authorizes rollback to a playable head"),
        StaysSealedWhileMissing(Added[0],*Coordinator,[](){}))) return false;
    if (!TestTrue(TEXT("A positive manual probe still seals the run if the file disappears before the next pump"),
        Coordinator->RequestRecovery() &&
        StaysSealedWhileMissing(Added[0],*Coordinator,[&](){ Adapter->PumpCheckpoint(Director); }))) return false;
    if (!TestTrue(TEXT("A repaired normal ending goes straight to export on the original branch"),
        Coordinator->RequestRecovery() && PumpTo(State::Export) && !Coordinator->GetPendingEndingCommitId().IsValid() &&
        Adapter->View()->recoveryGeneration==2 && Adapter->View()->phase==ExperimentPhase::Ended &&
        FindManifests(Checkpoints).Num()==Before.Num()+1 && Audio->IsCheckpointMediaFrozen(RestoredBinding))) return false;
    for (int Attempt=0; Attempt!=3; ++Attempt)
    {
        Adapter->PumpCheckpoint(Director);
        if (!TestTrue(TEXT("A failed export attempt keeps the durable ending"),Coordinator->GetState()==State::Export &&
            Adapter->View()->phase==ExperimentPhase::Ended && !Coordinator->AllowsGameplay())) return false;
    }
    Adapter->PumpCheckpoint(Director);
    TArray<uint8> Untouched;
    if (!TestTrue(TEXT("The fourth failed export pauses with manual new-run eligibility and leaves the obstruction intact"),
        Coordinator->GetState()==State::ExportPaused && Coordinator->CanBeginNewRun() && !Coordinator->RequestRecovery() &&
        FFileHelper::LoadFileToArray(Untouched,*Results) && Untouched==Obstruction)) return false;
    if (!FPlatformFileManager::Get().GetPlatformFile().MoveFile(*(Root / TEXT("operator-retained.bin")),*Results)) return false;
    if (!TestTrue(TEXT("After operator repair, the saved terminal exports without replaying the world"),
        Coordinator->RetryExport() && PumpTo(State::Terminal) && Coordinator->CanBeginNewRun() &&
        Adapter->View()->recoveryGeneration==2 && Adapter->View()->phase==ExperimentPhase::Ended)) return false;
    TArray<uint8> Result;
    const FString File = Root / TEXT("Results") / (LexToString(Run) + TEXT(".jsonl"));
    if (!FFileHelper::LoadFileToArray(Result,*File)) return false;
    Adapter->UnbindWorld(Director);
    if (!Audit.AcquireExistingRunLease(Root/TEXT("Runs"),Run) || Audit.LoadVerified({},Point)!=ECheckpointHistory::Verified ||
        !Point || !FExperimentSnapshotCodec::DecodeVerified(*Point,V)) return false;
    TestTrue(TEXT("Terminal references the restored branch, its lineage and exact output bytes"),
        Point->Get().IsTerminal() && Point->Get().GetSerial()==4 && V.CommitId==Ending &&
        !V.Session.state.technicallyEndedAt && V.LatestRecoverySource==Playable &&
        V.RecoveryTiming.recoveries==1 && V.RecoveryTiming.missingInterval && Result==V.CommittedResultLine);
    TestTrue(TEXT("Committed ending seals prior playable checkpoints"),
        Audit.LoadVerified(Playable,Point)==ECheckpointHistory::Conflict && !Point);
    Audit.ReleaseRunLease();
    Director=World->SpawnActor<AExperimentWorldDirector>();
    if (Adapter->BindPersistentWorld(Director,Root,Run)!=Run) return false;
    Coordinator=Adapter->GetRecoveryCoordinator();
    TArray<uint8> Reopened;
    if (!TestTrue(TEXT("The first terminal read on reopen seals this run before the recovery pump"),
        Coordinator && Coordinator->CanRestoreTerminalWithoutWorld() &&
        StaysSealedWhileMissing(Added[0],*Coordinator,[&](){ Adapter->PumpCheckpoint(Director); }) &&
        Coordinator->RequestRecovery())) return false;
    TestTrue(TEXT("Restarting the sealed run shows its existing result without a playable generation or another output"),
        Coordinator->CanRestoreTerminalWithoutWorld() && PumpTo(State::Terminal) && !Coordinator->AllowsGameplay() &&
        Adapter->View()->phase==ExperimentPhase::Ended && FFileHelper::LoadFileToArray(Reopened,*File) && Reopened==Result &&
        !FPlatformFileManager::Get().GetPlatformFile().DirectoryExists(
            *(Root / TEXT("Runs") / LexToString(Run) / TEXT("RecoveryGenerations/3"))));
    AddInfo(TEXT("Isolated lifecycle data: ")+Root);
    Adapter->UnbindWorld(Director);
    Director=World->SpawnActor<AExperimentWorldDirector>();
    const uint64 FaultRun=Adapter->BindPersistentWorld(Director,Root,0);
    Coordinator=Adapter->GetRecoveryCoordinator();
    return FaultRun && FaultRun!=Run &&
        VerifyContinuationFailure(*this,*Adapter,*Director,FaultRun,Root / TEXT("Runs"),PumpTo);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointTechnicalSeal,"UEgame.B12.Checkpoint.TechnicalSeal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCheckpointTechnicalSeal::RunTest(const FString&)
{
    using State=EExperimentRecoveryState;
    auto* Policy=LoadObject<UExperimentCheckpointConfig>(nullptr,
        TEXT("/Game/UEgame/Persistence/DA_ExperimentCheckpoint.DA_ExperimentCheckpoint"));
    if (!Policy) return false;
    TGuardValue<int32> DiagnosticCapacity(Policy->MaxDiagnostics,2);
    UGameInstance* Instance=NewObject<UGameInstance>(GEngine);
    Instance->InitializeStandalone();
    auto* World=Instance->GetWorld();
    auto* Adapter=Instance->GetSubsystem<UExperimentSubsystem>();
    auto* Director=World->SpawnActor<AExperimentWorldDirector>();
    ON_SCOPE_EXIT
    {
        Adapter->UnbindWorld(Director);
        Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
    };
    const FString Root=FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir()) /
        TEXT("B12") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const uint64 Run=Adapter->BindPersistentWorld(Director,Root,0);
    auto* Recovery=Adapter->GetRecoveryCoordinator();
    auto* Spatial=Director->GetSpatialRoot();
    auto* Surface=Spatial ? Spatial->FindComponentByClass<UStaticMeshComponent>() : nullptr;
    if (!Run || !Recovery || !Surface) return false;
    for (int I=0; I<20 && !Recovery->AllowsGameplay(); ++I) Adapter->PumpCheckpoint(Director);
    if (!Adapter->NotifyBootstrapReady(Director,Run) || !Recovery->RequestCheckpoint()) return false;
    const auto Response=Surface->GetCollisionResponseToChannel(ECC_Pawn);
    Surface->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
    Adapter->PumpCheckpoint(Director);
    if (!TestTrue(TEXT("The operator may end this failed run explicitly"),
        Recovery->GetState()==State::RecoveryPaused && Recovery->RequestTechnicalEnd())) return false;
    const auto Decision=Adapter->CaptureSession(Director,{Run,0,70});
    Adapter->PumpCheckpoint(Director);
    if (!TestTrue(TEXT("Invalid geometry leaves the technical ending unpublished"),
        Decision && Decision->state.technicallyEndedAt && Recovery->GetState()==State::RecoveryPaused &&
        !Recovery->CanBeginNewRun() && !Recovery->AllowsGameplay())) return false;
    Surface->SetCollisionResponseToChannel(ECC_Pawn,Response);
    if (!TestTrue(TEXT("Operator confirmation retries the pending ending after the owner becomes ready"),
        Recovery->RequestTechnicalEnd())) return false;
    for (int I=0; I<20 && Recovery->GetState()!=State::Terminal; ++I) Adapter->PumpCheckpoint(Director);
    if (!TestTrue(TEXT("Only the durable technical ending enables another run"),
        Recovery->GetState()==State::Terminal && Recovery->CanBeginNewRun() && !Recovery->AllowsGameplay())) return false;
    Adapter->UnbindWorld(Director);
    FExperimentCheckpointStore Store;
    TOptional<FVerifiedCommittedCheckpoint> Source;
    FCheckpointEnvelope Sealed;
    TArray<uint8> Result;
    if (!Store.AcquireExistingRunLease(Root / TEXT("Runs"),Run) ||
        Store.LoadVerified({},Source)!=ECheckpointHistory::Verified || !Source || !Source->Get().IsTerminal() ||
        !FExperimentSnapshotCodec::DecodeVerified(*Source,Sealed) ||
        !FFileHelper::LoadFileToArray(Result,*(Root / TEXT("Results") / (LexToString(Run)+TEXT(".jsonl"))))) return false;
    const FUTF8ToTCHAR Record(reinterpret_cast<const ANSICHAR*>(Result.GetData()),Result.Num());
    const FString Text(Record.Length(),Record.Get());
    if (!TestTrue(TEXT("The sealed outcome preserves the original technical decision and never attributes a player death"),
        Sealed.Session.state.technicallyEndedAt &&
        Sealed.Session.state.technicallyEndedAt->realSeconds==Decision->state.technicallyEndedAt->realSeconds &&
        Sealed.Session.state.technicallyEndedAt->engineWorldSeconds==Decision->state.technicallyEndedAt->engineWorldSeconds &&
        Result==Sealed.CommittedResultLine && Sealed.Diagnostics.Num()==Policy->MaxDiagnostics &&
        Text.Contains(TEXT("\"Ending\":\"TechnicalAbort\"")) && Text.Contains(TEXT("\"PlayerDied\":null")))) return false;
    Store.ReleaseRunLease();
    const FString Output=Root / TEXT("Results") / (LexToString(Run)+TEXT(".jsonl"));
    if (!FPlatformFileManager::Get().GetPlatformFile().MoveFile(*(Output+TEXT(".original")),*Output) ||
        Adapter->BindPersistentWorld(Director,Root,Run)!=Run) return false;
    Recovery=Adapter->GetRecoveryCoordinator();
    if (!Recovery) return false;
    for (int I=0; I<20 && Recovery->GetState()!=State::Terminal; ++I) Adapter->PumpCheckpoint(Director);
    TArray<uint8> Rebuilt;
    return TestTrue(TEXT("A sealed run with a full diagnostic history still restores and re-exports its exact result"),
        Recovery->GetState()==State::Terminal && Recovery->CanBeginNewRun() && !Recovery->AllowsGameplay() &&
        FFileHelper::LoadFileToArray(Rebuilt,*Output) && Rebuilt==Result);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointLegacyRecovery,"UEgame.B12.Checkpoint.LegacyRecovery",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCheckpointLegacyRecovery::RunTest(const FString&)
{
    using namespace experiment;
    using State=EExperimentRecoveryState;
    const FString Data=FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir()) /
        TEXT("B12") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FString Runs=Data / TEXT("Runs");
    auto* Instance=NewObject<UGameInstance>(GEngine);
    Instance->InitializeStandalone();
    auto* World=Instance->GetWorld();
    auto* Host=Instance->GetSubsystem<UExperimentSubsystem>();
    auto* Director=World->SpawnActor<AExperimentWorldDirector>();
    ON_SCOPE_EXIT
    {
        Host->UnbindWorld(Director);
        Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
    };
    const uint64 Run=Host->BindPersistentWorld(Director,Data,0);
    auto* Recovery=Host->GetRecoveryCoordinator();
    auto PumpTo=[&](State Wanted)
    {
        for (int I=0; I<100 && Recovery->GetState()!=Wanted; ++I) Host->PumpCheckpoint(Director);
        if (Recovery->GetState()!=Wanted) AddInfo(Recovery->GetLastDiagnostic());
        return Recovery->GetState()==Wanted;
    };
    auto OpenSaved=[&]()
    {
        Director=World->SpawnActor<AExperimentWorldDirector>();
        if (Host->BindPersistentWorld(Director,Data,Run)!=Run) return false;
        Recovery=Host->GetRecoveryCoordinator();
        return Recovery && Recovery->RequestRecovery();
    };
    auto ReadHead=[&](FExperimentCheckpointStore& Store,FCheckpointEnvelope& Cut)
    {
        TOptional<FVerifiedCommittedCheckpoint> Head;
        return Store.AcquireExistingRunLease(Runs,Run) && Store.LoadVerified({},Head)==ECheckpointHistory::Verified &&
            Head && FExperimentSnapshotCodec::DecodeVerified(*Head,Cut);
    };
    if (!Run || !Recovery || !PumpTo(State::Idle) || !Host->NotifyBootstrapReady(Director,Run) ||
        !Recovery->RequestCheckpoint() || !PumpTo(State::Idle)) return false;
    Host->UnbindWorld(Director);
    if (!OpenSaved() || !PumpTo(State::Idle)) return false;
    Host->UnbindWorld(Director);
    FExperimentCheckpointStore Audit;
    FCheckpointEnvelope Legacy;
    if (!TestTrue(TEXT("The old-format fixture starts with a real resumed rescue and one known recovery"),
        ReadHead(Audit,Legacy) && Legacy.Session.state.worldStartedAt && Legacy.Session.source.generation==1 &&
        Legacy.RecoveryTiming.recoveries==1 && Legacy.RecoveryTiming.missingInterval)) return false;
    // The first layout represented the timing ledger but had no latest-source field.
    Legacy.FormatVersion=1;
    Legacy.LatestRecoverySource.Invalidate();
    Legacy.CommitId=FGuid::NewGuid();
    TArray<uint8> Bytes;
    if (!FExperimentSnapshotCodec::EncodeBundle(Legacy,Bytes)) return false;
    const auto Published=Audit.Prepare(MoveTemp(Bytes),false,{},Legacy.CommitId);
    if (!Published || Audit.PublishOnce(*Published)!=checkpoint::CommitEvidence::Committed) return false;
    Audit.ReleaseRunLease();
    if (!OpenSaved() || !PumpTo(State::Idle)) return false;
    Host->UnbindWorld(Director);
    FCheckpointEnvelope Continued;
    if (!TestTrue(TEXT("A playable v1 load publishes a current continuation with its real lineage and accumulated timing"),
        ReadHead(Audit,Continued) && Continued.FormatVersion==FCheckpointEnvelope::CurrentFormat && Continued.Session.source.generation==2 &&
        Continued.LatestRecoverySource==Legacy.CommitId && Continued.RecoveryTiming.recoveries==2 &&
        Continued.RecoveryTiming.missingInterval &&
        Continued.RecoveryTiming.knownRecoverySeconds>=Legacy.RecoveryTiming.knownRecoverySeconds &&
        Continued.RecoveryTiming.knownDiscardedSeconds==Legacy.RecoveryTiming.knownDiscardedSeconds)) return false;
    Audit.ReleaseRunLease();
    if (!OpenSaved()) return false;
    auto* Spherical=Director->GetSpatialRoot();
    auto* Surface=Spherical ? Spherical->FindComponentByClass<UStaticMeshComponent>() : nullptr;
    if (!Surface) return false;
    const auto Original=Surface->GetCollisionResponseToChannel(ECC_Pawn);
    Surface->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
    if (!TestTrue(TEXT("Technical termination requested after preflight failure leaves the blank host unpublished"),
        PumpTo(State::RecoveryPaused) && Host->View()->phase==ExperimentPhase::Preparing &&
        Recovery->RequestTechnicalEnd() && Host->View()->phase==ExperimentPhase::Preparing &&
        !Recovery->AllowsGameplay() && !Recovery->CanBeginNewRun())) return false;
    Surface->SetCollisionResponseToChannel(ECC_Pawn,Original);
    if (!PumpTo(State::Commit)) return false;
    const FString Checkpoints=Runs / LexToString(Run) / TEXT("Checkpoints");
    auto Manifests=[&](){ return FindManifests(Checkpoints); };
    const auto Before=Manifests();
    const FGuid Exhausted=Recovery->GetPendingEndingCommitId();
    const auto OriginalDecision=Host->CaptureSession(Director,{Run,Host->View()->recoveryGeneration,90});
    if (Before.IsEmpty() || !Exhausted.IsValid() || !OriginalDecision || !OriginalDecision->state.technicallyEndedAt) return false;
    {
        const HANDLE Locked=LockManifest(Before[0]);
        if (Locked==INVALID_HANDLE_VALUE) return false;
        ON_SCOPE_EXIT { ::CloseHandle(Locked); };
        for (int Attempt=0; Attempt<4; ++Attempt)
        {
            if (!TestTrue(TEXT("Every automatic probe uses the original ending commit"),
                Recovery->GetState()==State::Commit && Recovery->GetPendingEndingCommitId()==Exhausted)) return false;
            Host->PumpCheckpoint(Director);
        }
        if (!TestTrue(TEXT("Four unreadable-history probes leave the restored technical decision pending and closed"),
            Recovery->GetState()==State::RecoveryPaused && Host->View()->phase==ExperimentPhase::Ended &&
            !Recovery->RequestRecovery() && !Recovery->AllowsGameplay() && Manifests().Num()==Before.Num())) return false;
    }
    if (!TestTrue(TEXT("After repair an explicit retry opens a fresh commit without replenishing the failed one"),
        Recovery->RequestRecovery() && Recovery->GetState()==State::Commit &&
        Recovery->GetPendingEndingCommitId().IsValid() && Recovery->GetPendingEndingCommitId()!=Exhausted)) return false;
    const FGuid Replacement=Recovery->GetPendingEndingCommitId();
    Host->PumpCheckpoint(Director);
    auto After=Manifests();
    if (!TestEqual(TEXT("One terminal manifest reached disk"),After.Num(),Before.Num()+1)) return false;
    After.RemoveAll([&](const FString& Path){ return Before.Contains(Path); });
    FCheckpointEnvelope OnDisk;
    TArray<uint8> TerminalBytes;
    if (After.Num()!=1 || !FFileHelper::LoadFileToArray(TerminalBytes,*(FPaths::GetPath(After[0]) / TEXT("bundle.bin"))) ||
        !FExperimentSnapshotCodec::DecodeAndValidate(TerminalBytes,OnDisk) || !OnDisk.Session.state.technicallyEndedAt) return false;
    if (!TestTrue(TEXT("The new commit retains the technical decision and both original time stamps"),
        OnDisk.CommitId==Replacement &&
        OnDisk.Session.state.technicallyEndedAt->realSeconds==OriginalDecision->state.technicallyEndedAt->realSeconds &&
        OnDisk.Session.state.technicallyEndedAt->engineWorldSeconds==OriginalDecision->state.technicallyEndedAt->engineWorldSeconds))
        return false;
    {
        const HANDLE Locked=LockManifest(After[0]);
        if (Locked==INVALID_HANDLE_VALUE) return false;
        ON_SCOPE_EXIT { ::CloseHandle(Locked); };
        Host->PumpCheckpoint(Director);
        if (!TestTrue(TEXT("Published bytes with an unreadable receipt cannot activate, export or start another run"),
            Recovery->GetState()==State::RecoveryPaused && !Recovery->RequestRecovery() &&
            !Recovery->CanBeginNewRun() && !Recovery->AllowsGameplay())) return false;
    }
    if (!TestTrue(TEXT("A missing acknowledged technical ending cannot be replaced by a new commit"),
        StaysSealedWhileMissing(After[0],*Recovery,[](){}))) return false;
    if (!TestTrue(TEXT("Repairing the published receipt exports the original ending without a second generation"),
        Recovery->RequestRecovery() && PumpTo(State::Terminal) && Manifests().Num()==Before.Num()+1 &&
        !Recovery->AllowsGameplay() && Host->View()->recoveryGeneration==4)) return false;
    TArray<uint8> Exported;
    if (!FFileHelper::LoadFileToArray(Exported,*(Data / TEXT("Results") / (LexToString(Run)+TEXT(".jsonl")))) ||
        Exported!=OnDisk.CommittedResultLine) return false;
    Host->UnbindWorld(Director);
    FCheckpointEnvelope Sealed;
    return TestTrue(TEXT("Ending retains rescue history, loads a fresh generation and seals the selected continuation"),
        ReadHead(Audit,Sealed) && Sealed.CommitId==OnDisk.CommitId && Sealed.ResultId==OnDisk.ResultId &&
        Sealed.Session.state.technicallyEndedAt && Sealed.Session.state.worldStartedAt &&
        Sealed.Session.state.worldStartedAt->realSeconds==Legacy.Session.state.worldStartedAt->realSeconds &&
        Sealed.Session.state.worldStartedAt->engineWorldSeconds==Legacy.Session.state.worldStartedAt->engineWorldSeconds &&
        Sealed.Session.source.generation==4 && Sealed.LatestRecoverySource==Continued.CommitId &&
        Sealed.RecoveryTiming.recoveries==3 && Sealed.RecoveryTiming.missingInterval);
}
#endif
