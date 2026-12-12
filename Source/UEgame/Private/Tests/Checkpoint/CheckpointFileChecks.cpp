#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Misc/AutomationTest.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Persistence/ExperimentCheckpointStore.h"
#include "Windows/WindowsHWrapper.h"

namespace
{
bool ProbeFromAnotherProcess(const FString& SourceDir,const FString& TargetDir,const FString& LogFile,
    bool bLeaseHeld,FAutomationTestBase& Test)
{
    TCHAR SystemDir[MAX_PATH]{};
    const UINT Length = ::GetSystemDirectoryW(SystemDir,UE_ARRAY_COUNT(SystemDir));
    if (!Length || Length>=UE_ARRAY_COUNT(SystemDir)) return false;
    auto& Files=FPlatformFileManager::Get().GetPlatformFile();
    FString Executable=FString(SystemDir) / TEXT("robocopy.exe");
    auto Source=Files.ConvertToAbsolutePathForExternalAppForRead(*SourceDir);
    auto Target=Files.ConvertToAbsolutePathForExternalAppForWrite(*TargetDir);
    auto Log=Files.ConvertToAbsolutePathForExternalAppForWrite(*LogFile);
    FPaths::MakePlatformFilename(Executable);
    FPaths::MakePlatformFilename(Source);
    FPaths::MakePlatformFilename(Target);
    FPaths::MakePlatformFilename(Log);
    const FString Arguments=FString::Printf(TEXT("\"%s\" \"%s\" writer.lock /R:0 /W:0 /IS /IT /FP /NJH /NJS /UNILOG:\"%s\""),
        *Source,*Target,*Log);
    uint32 Pid{};
    auto Child=FPlatformProcess::CreateProc(*Executable,*Arguments,false,true,true,&Pid,0,nullptr,nullptr);
    if (!Child.IsValid()) return false;
    const double Deadline=FPlatformTime::Seconds()+15.;
    while (FPlatformProcess::IsProcRunning(Child) && FPlatformTime::Seconds()<Deadline)
        FPlatformProcess::Sleep(0.01f);
    if (FPlatformProcess::IsProcRunning(Child)) FPlatformProcess::TerminateProc(Child);
    FPlatformProcess::WaitForProc(Child);
    int32 Code=-1;
    const bool bExited=FPlatformProcess::GetProcReturnCode(Child,&Code);
    FPlatformProcess::CloseProc(Child);
    FString Receipt;
    const bool bReceipt=FFileHelper::LoadFileToString(Receipt,*LogFile);
    Test.AddInfo(FString::Printf(TEXT("External writer PID=%u exit=%d target=%s receipt=%s"),Pid,Code,*Target,*Log));
    if (!Pid || Pid==FPlatformProcess::GetCurrentProcessId() || !bExited || !bReceipt ||
        !Receipt.Contains(TEXT("writer.lock"))) return false;
    // Robocopy's exit status is a bitmask. Its Unicode log retains the actual Win32 error.
    return bLeaseHeld ? Code==8 && Receipt.Contains(TEXT("0x00000020")) : Code==1;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointFileChecks, "UEgame.B12.Checkpoint.FileCommit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCheckpointFileChecks::RunTest(const FString&)
{
    using namespace experiment::checkpoint;
    const FString Root = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir()) /
        TEXT("B12") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    constexpr uint64 Run = 9;
    const TArray<uint8> InitialBytes{0, 1, 255}, LaterBytes{2, 7, 3};
    auto& Files = FPlatformFileManager::Get().GetPlatformFile();
    FExperimentCheckpointStore Store, CompetingWriter;
    if (!TestTrue(TEXT("Acquire isolated run lease"), Store.AcquireRunLease(Root, Run))) return false;
    TestFalse(TEXT("Second writer cannot acquire the held run"), CompetingWriter.AcquireRunLease(Root, Run));
    const FString RunDirectory=Root / LexToString(Run);
    const FString ProbeSource=Root / TEXT("probe");
    const TArray<uint8> ProbeBytes{6,2,7,5};
    if (!Files.CreateDirectoryTree(*ProbeSource) ||
        !FFileHelper::SaveArrayToFile(ProbeBytes,*(ProbeSource / TEXT("writer.lock")))) return false;
    TestTrue(TEXT("A separate writer receives Win32 sharing violation 32 on the held lease"),
        ProbeFromAnotherProcess(ProbeSource,RunDirectory,Root / TEXT("held.log"),true,*this));
    auto First = Store.Prepare(InitialBytes, false);
    auto Rival = Store.Prepare(LaterBytes, false);
    if (!TestTrue(TEXT("Prepared fixed bytes and independent IDs"), First.IsSet() && Rival.IsSet())) return false;
    const FString Checkpoints = Root / LexToString(Run) / TEXT("Checkpoints");
    const FString Dir = Checkpoints / First->GetCheckpointId().ToString(EGuidFormats::Digits);
    if (!Files.CreateDirectoryTree(*Dir) || !FFileHelper::SaveArrayToFile(InitialBytes, *(Dir / TEXT("bundle.bin"))))
        return false;
    TestTrue(TEXT("An orphan payload is uncommitted"), Store.ProbeCommit(*First) == CommitEvidence::NotCommitted);
    TestTrue(TEXT("Publish existing payload and verify manifest last"), Store.PublishOnce(*First) == CommitEvidence::Committed);
    TestTrue(TEXT("Repeated publish only verifies"), Store.PublishOnce(*First) == CommitEvidence::Committed);
    TestTrue(TEXT("Stale sibling cannot fork history"), Store.PublishOnce(*Rival) == CommitEvidence::Conflict);
    TOptional<FVerifiedCommittedCheckpoint> Loaded;
    TestTrue(TEXT("Read the verified payload"), Store.LoadVerified({}, Loaded) == ECheckpointHistory::Verified &&
        Loaded && Loaded->Get().GetPayload() == InitialBytes && Loaded->Get().GetCommitId() == First->GetCommitId());

    auto Next = Store.Prepare(LaterBytes, false, First->GetCommitId());
    if (!TestTrue(TEXT("Prepare a continuation"), Next.IsSet())) return false;
    const FString NextDir = Checkpoints / Next->GetCheckpointId().ToString(EGuidFormats::Digits);
    if (!Files.CreateDirectoryTree(*NextDir) || !FFileHelper::SaveArrayToFile(InitialBytes, *(NextDir / TEXT("bundle.bin"))))
        return false;
    TestTrue(TEXT("Different existing payload cannot be replaced"), Store.PublishOnce(*Next) == CommitEvidence::Conflict);
    TestTrue(TEXT("No commit marker for the conflicting payload"), !Files.FileExists(*(NextDir / TEXT("commit.json"))));
    auto Terminal = Store.Prepare(LaterBytes, true, First->GetCommitId());
    if (!TestTrue(TEXT("Prepare a terminal child of the current generation"), Terminal.IsSet())) return false;
    TestTrue(TEXT("Terminal becomes durable"), Store.PublishOnce(*Terminal) == CommitEvidence::Committed);
    Store.ReleaseRunLease();
    TArray<uint8> ActualBytes;
    TestTrue(TEXT("The active lease prevented the external bytes from reaching the lock file"),
        FFileHelper::LoadFileToArray(ActualBytes,*(RunDirectory / TEXT("writer.lock"))) && ActualBytes.IsEmpty());
    TestTrue(TEXT("After release an external writer copies the same bytes to the same lock file"),
        ProbeFromAnotherProcess(ProbeSource,RunDirectory,Root / TEXT("released.log"),false,*this) &&
        FFileHelper::LoadFileToArray(ActualBytes,*(RunDirectory / TEXT("writer.lock"))) && ActualBytes==ProbeBytes);
    if (!TestTrue(TEXT("Reopen the same run after lease release"), CompetingWriter.AcquireRunLease(Root, Run))) return false;
    TestTrue(TEXT("Reopened latest is terminal"), CompetingWriter.LoadVerified({}, Loaded) == ECheckpointHistory::Verified &&
        Loaded && Loaded->Get().IsTerminal() && Loaded->Get().GetRecoverySource() == First->GetCommitId());
    TestTrue(TEXT("Prior playable generation is sealed"),
        CompetingWriter.LoadVerified(First->GetCommitId(), Loaded) == ECheckpointHistory::Conflict && !Loaded);
    TestFalse(TEXT("A terminal run cannot prepare another generation"), CompetingWriter.Prepare(InitialBytes, false).IsSet());
    const FString TerminalDir = Checkpoints / Terminal->GetCheckpointId().ToString(EGuidFormats::Digits);
    if (!FFileHelper::SaveArrayToFile(InitialBytes, *(TerminalDir / TEXT("bundle.bin")))) return false;
    TestTrue(TEXT("Corrupt terminal cannot roll back to older play"),
        CompetingWriter.LoadVerified({}, Loaded) == ECheckpointHistory::Conflict && !Loaded);
    CompetingWriter.ReleaseRunLease();
    if (!TestTrue(TEXT("Lease a fresh, separate run"), Store.AcquireRunLease(Root, Run + 1))) return false;
    uint64 Reserved{};
    if (!TestTrue(TEXT("A fresh lease reserves beyond the revoked generation"),
        Store.ReserveRecoveryGeneration(3,Reserved) && Reserved==4)) return false;
    Store.ReleaseRunLease();
    if (!TestTrue(TEXT("Only a held lease can reserve; reopening skips an uncommitted reservation"),
        !Store.ReserveRecoveryGeneration(0,Reserved) && !Reserved && Store.AcquireExistingRunLease(Root,Run+1) &&
        Store.ReserveRecoveryGeneration(0,Reserved) && Reserved==5 &&
        !Store.ReserveRecoveryGeneration(MAX_uint64,Reserved) && !Reserved)) return false;
    const FString LostRoot = Root / LexToString(Run + 1) / TEXT("Checkpoints");
    if (!Files.DeleteDirectory(*LostRoot) || !FFileHelper::SaveArrayToFile(InitialBytes, *LostRoot)) return false;
    TestTrue(TEXT("Unreadable generation inventory cannot authorize an empty history"),
        Store.LoadVerified({}, Loaded) == ECheckpointHistory::Indeterminate && !Loaded &&
        !Store.Prepare(InitialBytes, false).IsSet());
    Store.ReleaseRunLease();
    AddInfo(TEXT("Isolated run data: ") + Root);
    return true;
}
#endif
