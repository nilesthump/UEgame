#include "Persistence/ExperimentCheckpointStore.h"
#include "Persistence/CheckpointFilePublication.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformFileManager.h"
#include "IO/IoHash.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
using experiment::checkpoint::CommitEvidence;
enum class EFileRead { Present, Missing, Unknown, Invalid };
constexpr int64 MaxPayload = 256LL * 1024 * 1024;
constexpr int64 MaxManifest = 16 * 1024;

IPlatformFile& Files() { return FPlatformFileManager::Get().GetPlatformFile(); }
FString IdText(const FGuid& Id) { return Id.ToString(EGuidFormats::Digits); }

EFileRead ReadBytes(const FString& Path, int64 Limit, TArray<uint8>& Out)
{
    Out.Reset();
    TUniquePtr<IFileHandle> Reader(Files().OpenRead(*Path));
    if (!Reader)
    {
#if PLATFORM_WINDOWS
        const FString Native = Files().ConvertToAbsolutePathForExternalAppForRead(*Path);
        WIN32_FILE_ATTRIBUTE_DATA Info{};
        if (!::GetFileAttributesExW(*Native, GetFileExInfoStandard, &Info))
        {
            const DWORD Reason = ::GetLastError();
            if (Reason == ERROR_FILE_NOT_FOUND || Reason == ERROR_PATH_NOT_FOUND) return EFileRead::Missing;
        }
#endif
        return EFileRead::Unknown;
    }
    const int64 Size = Reader->Size();
    if (Size < 0) return EFileRead::Unknown;
    if (!Size || Size > Limit) return EFileRead::Invalid;
    Out.SetNumUninitialized(static_cast<int32>(Size));
    return Reader->Read(Out.GetData(), Size) ? EFileRead::Present : EFileRead::Unknown;
}

}

CommitEvidence CheckpointFiles::Probe(const FString& Path, const TArray<uint8>& Expected, int64 Limit)
{
    TArray<uint8> Bytes;
    switch (ReadBytes(Path, Limit, Bytes))
    {
    case EFileRead::Present: return Bytes == Expected ? CommitEvidence::Committed : CommitEvidence::Conflict;
    case EFileRead::Missing: return CommitEvidence::NotCommitted;
    case EFileRead::Invalid: return CommitEvidence::Conflict;
    default: return CommitEvidence::Indeterminate;
    }
}

CommitEvidence CheckpointFiles::Publish(const FString& Target, const TArray<uint8>& Bytes, int64 Limit)
{
    const auto Existing = Probe(Target, Bytes, Limit);
    if (Existing != CommitEvidence::NotCommitted) return Existing;
    const FString Temp = Target + TEXT(".") + IdText(FGuid::NewGuid()) + TEXT(".tmp");
    TUniquePtr<IFileHandle> Writer(Files().OpenWrite(*Temp));
    if (!Writer || !Writer->Write(Bytes.GetData(), Bytes.Num()) || !Writer->Flush(true))
        return CommitEvidence::NotCommitted;
    Writer.Reset();
    if (Probe(Temp, Bytes, Limit) != CommitEvidence::Committed) return CommitEvidence::NotCommitted;
    // Win64 IPlatformFile::MoveFile is a no-replacement rename. The return
    // value alone cannot show whether the intended bytes are now durable.
    Files().MoveFile(*Target, *Temp);
    return Probe(Target, Bytes, Limit);
}

namespace
{
// UE's Win64 IterateDirectory returns true even when FindFirstFile or a later
// FindNextFile fails. Only a complete enumeration can establish the durable head.
bool ReadDirectories(const FString& Directory, TArray<FString>& Out,bool bAllowMissing=false)
{
#if PLATFORM_WINDOWS
    const FString Native = Files().ConvertToAbsolutePathForExternalAppForRead(*Directory);
    const DWORD Attributes = ::GetFileAttributesW(*Native);
    if (Attributes == INVALID_FILE_ATTRIBUTES)
    {
        const DWORD Why = ::GetLastError();
        return bAllowMissing && (Why == ERROR_FILE_NOT_FOUND || Why == ERROR_PATH_NOT_FOUND);
    }
    if (!(Attributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    WIN32_FIND_DATAW Entry{};
    const HANDLE Handle = ::FindFirstFileW(*(Native / TEXT("*")), &Entry);
    if (Handle == INVALID_HANDLE_VALUE) return ::GetLastError() == ERROR_FILE_NOT_FOUND;
    do
    {
        if ((Entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && FCString::Strcmp(Entry.cFileName, TEXT(".")) &&
            FCString::Strcmp(Entry.cFileName, TEXT("..")))
            Out.Add(Directory / Entry.cFileName);
    } while (::FindNextFileW(Handle, &Entry));
    const DWORD LastErrorCode = ::GetLastError();
    ::FindClose(Handle);
    return LastErrorCode == ERROR_NO_MORE_FILES;
#else
    return false;
#endif
}
}

bool FExperimentCheckpointStore::AcquireRunLease(const FString& RunsRoot, uint64 InRun)
{
    if (Lease || !InRun || RunsRoot.IsEmpty()) return false;
#if !PLATFORM_WINDOWS
    return false;
#else
    const FString RunDir = FPaths::ConvertRelativePathToFull(RunsRoot) / LexToString(InRun);
    const FString Checkpoints = RunDir / TEXT("Checkpoints");
    if (!Files().CreateDirectoryTree(*Checkpoints)) return false;
    return AcquireExistingRunLease(RunsRoot,InRun);
#endif
}

bool FExperimentCheckpointStore::AcquireExistingRunLease(const FString& RunsRoot,uint64 InRun)
{
#if PLATFORM_WINDOWS
    if (Lease || !InRun || RunsRoot.IsEmpty()) return false;
    const FString RunDir = FPaths::ConvertRelativePathToFull(RunsRoot) / LexToString(InRun);
    const FString Checkpoints = RunDir / TEXT("Checkpoints");
    if (!Files().DirectoryExists(*Checkpoints)) return false;
    const FString NativeLock = Files().ConvertToAbsolutePathForExternalAppForWrite(*(RunDir / TEXT("writer.lock")));
    HANDLE Handle = ::CreateFileW(*NativeLock,GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (Handle == INVALID_HANDLE_VALUE) return false;
    Lease = Handle;
    RunId = InRun;
    CheckpointRoot = Checkpoints;
    return true;
#else
    return false;
#endif
}

bool FExperimentCheckpointStore::DiscoverRuns(const FString& RunsRoot,TArray<FCheckpointRunEntry>& Out)
{
    Out.Reset();
    TArray<FString> Directories;
    if (RunsRoot.IsEmpty() || !ReadDirectories(FPaths::ConvertRelativePathToFull(RunsRoot),Directories,true)) return false;
    for (const auto& Path : Directories)
    {
        const FString Name = FPaths::GetCleanFilename(Path);
        uint64 Run{};
        if (!LexTryParseString(Run,*Name) || !Run || Name != LexToString(Run)) continue;
        FExperimentCheckpointStore Reader;
        FCheckpointRunEntry Entry{Run,ECheckpointHistory::Indeterminate,false};
        if (Reader.AcquireExistingRunLease(RunsRoot,Run))
        {
            TOptional<FVerifiedCommittedCheckpoint> Source;
            Entry.History = Reader.LoadVerified({},Source);
            Entry.bTerminal = Source && Source->Get().IsTerminal();
        }
        Out.Add(Entry);
    }
    Out.Sort([](const auto& A,const auto& B){return A.Run < B.Run;});
    return true;
}

void FExperimentCheckpointStore::ReleaseRunLease()
{
#if PLATFORM_WINDOWS
    if (Lease) ::CloseHandle(Lease);
#endif
    Lease = nullptr;
    RunId = 0;
    CheckpointRoot.Empty();
}
FExperimentCheckpointStore::~FExperimentCheckpointStore()
{
    ReleaseRunLease();
}

bool FExperimentCheckpointStore::ReserveRecoveryGeneration(uint64 RevokedGeneration,uint64& ReservedGeneration) const
{
    ReservedGeneration=0;
#if PLATFORM_WINDOWS
    if (!Lease || !RunId) return false;
    const FString Directory=FPaths::GetPath(CheckpointRoot) / TEXT("RecoveryGenerations");
    TArray<FString> Records;
    if (!Files().CreateDirectoryTree(*Directory) || !ReadDirectories(Directory,Records)) return false;
    uint64 Highest=RevokedGeneration;
    for (const auto& Record : Records)
    {
        const FString Name=FPaths::GetCleanFilename(Record);
        uint64 Prior{};
        if (!LexTryParseString(Prior,*Name) || !Prior || Name!=LexToString(Prior)) return false;
        Highest=FMath::Max(Highest,Prior);
    }
    if (Highest==MAX_uint64) return false;
    // Reserve before any participant can see this identity, even if the process stops before its continuation commits.
    const FString Reservation=Directory / LexToString(Highest+1);
    const FString Native=Files().ConvertToAbsolutePathForExternalAppForWrite(*Reservation);
    if (!::CreateDirectoryW(*Native,nullptr)) return false;
    ReservedGeneration=Highest+1;
    return true;
#else
    return false;
#endif
}

bool FExperimentCheckpointStore::ReserveNewRun(const FString& RunsRoot, uint64& ReservedRunId)
{
    ReservedRunId = 0;
    if (Lease || RunsRoot.IsEmpty() || !Files().CreateDirectoryTree(*RunsRoot)) return false;
#if PLATFORM_WINDOWS
    const FGuid Unique = FGuid::NewGuid();
    const uint64 Candidate = (uint64(Unique.A) << 32) | Unique.B;
    if (!Candidate) return false;
    const FString RunPath = FPaths::ConvertRelativePathToFull(RunsRoot) / LexToString(Candidate);
    const FString Native = Files().ConvertToAbsolutePathForExternalAppForWrite(*RunPath);
    if (!::CreateDirectoryW(*Native,nullptr) || !AcquireRunLease(RunsRoot,Candidate)) return false;
    ReservedRunId = Candidate;
    return true;
#else
    return false;
#endif
}

TArray<uint8> FExperimentCheckpointStore::EncodeManifest(const FExperimentStoredCheckpoint& V)
{
    const FString Text = FString::Printf(
        TEXT("{\"Schema\":1,\"RunId\":\"%llu\",\"Serial\":\"%llu\",\"CheckpointId\":\"%s\",\"CommitId\":\"%s\",")
        TEXT("\"Parent\":\"%s\",\"RecoverySource\":\"%s\",\"Terminal\":%s,\"Bytes\":%d,\"Blake3_160\":\"%s\"}\n"),
        static_cast<unsigned long long>(V.RunId), static_cast<unsigned long long>(V.Serial),
        *IdText(V.Checkpoint), *IdText(V.Commit), *IdText(V.Parent), *IdText(V.RecoverySource),
        V.bTerminal ? TEXT("true") : TEXT("false"), V.Payload.Num(),
        *LexToString(FIoHash::HashBuffer(V.Payload.GetData(), V.Payload.Num())));
    const FTCHARToUTF8 Utf8(*Text);
    return TArray<uint8>(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
}

ECheckpointHistory FExperimentCheckpointStore::ReadGeneration(const FString& Directory, FExperimentStoredCheckpoint& V) const
{
    const auto Manifest = ReadBytes(Directory / TEXT("commit.json"), MaxManifest, V.Manifest);
    if (Manifest == EFileRead::Missing) return ECheckpointHistory::Empty;
    if (Manifest == EFileRead::Unknown) return ECheckpointHistory::Indeterminate;
    if (Manifest == EFileRead::Invalid) return ECheckpointHistory::Conflict;
    const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(V.Manifest.GetData()), V.Manifest.Num());
    TSharedPtr<FJsonObject> Object;
    const auto Reader = TJsonReaderFactory<>::Create(FString(Text.Length(), Text.Get()));
    if (!FJsonSerializer::Deserialize(Reader, Object) || !Object) return ECheckpointHistory::Conflict;
    const auto ReadId = [&](const TCHAR* Key, FGuid& Id) {
        FString Field;
        return Object->TryGetStringField(Key, Field) && FGuid::ParseExact(Field, EGuidFormats::Digits, Id);
    };
    FString Run, Serial;
    if (!Object->TryGetStringField(TEXT("RunId"), Run) || Run != LexToString(RunId) ||
        !Object->TryGetStringField(TEXT("Serial"), Serial) || !LexTryParseString(V.Serial, *Serial) || !V.Serial ||
        !ReadId(TEXT("CheckpointId"), V.Checkpoint) || !V.Checkpoint.IsValid() ||
        !ReadId(TEXT("CommitId"), V.Commit) || !V.Commit.IsValid() || !ReadId(TEXT("Parent"), V.Parent) ||
        !ReadId(TEXT("RecoverySource"), V.RecoverySource) || !Object->TryGetBoolField(TEXT("Terminal"), V.bTerminal) ||
        FPaths::GetCleanFilename(Directory) != IdText(V.Checkpoint)) return ECheckpointHistory::Conflict;
    V.RunId = RunId;
    const auto Payload = ReadBytes(Directory / TEXT("bundle.bin"), MaxPayload, V.Payload);
    if (Payload == EFileRead::Unknown) return ECheckpointHistory::Indeterminate;
    if (Payload != EFileRead::Present || EncodeManifest(V) != V.Manifest) return ECheckpointHistory::Conflict;
    return ECheckpointHistory::Verified;
}

ECheckpointHistory FExperimentCheckpointStore::ReadHistory(TArray<FExperimentStoredCheckpoint>& Ordered) const
{
    Ordered.Reset();
    if (!Lease) return ECheckpointHistory::Indeterminate;
    TArray<FExperimentStoredCheckpoint> Found;
    TArray<FString> Directories;
    if (!ReadDirectories(CheckpointRoot, Directories)) return ECheckpointHistory::Indeterminate;
    for (const FString& Entry : Directories)
    {
        FExperimentStoredCheckpoint Value;
        const ECheckpointHistory Status = ReadGeneration(Entry, Value);
        if (Status == ECheckpointHistory::Verified)
        {
            Value.Payload.Empty();
            Found.Add(MoveTemp(Value));
        }
        else if (Status != ECheckpointHistory::Empty) return Status;
    }
    Found.Sort([](const auto& A, const auto& B) { return A.GetSerial() < B.GetSerial(); });
    TSet<FGuid> Seen;
    FGuid Parent;
    for (int32 Index = 0; Index < Found.Num(); ++Index)
    {
        const auto& V = Found[Index];
        if (V.Serial != uint64(Index) + 1 || V.Parent != Parent || Seen.Contains(V.Commit) ||
            (V.RecoverySource.IsValid() && !Seen.Contains(V.RecoverySource)) ||
            (V.bTerminal && Index + 1 != Found.Num())) return ECheckpointHistory::Conflict;
        Seen.Add(V.Commit);
        Parent = V.Commit;
    }
    Ordered = MoveTemp(Found);
    return Ordered.IsEmpty() ? ECheckpointHistory::Empty : ECheckpointHistory::Verified;
}

ECheckpointHistory FExperimentCheckpointStore::LoadVerified(FGuid DesiredCommit,
                                                            TOptional<FVerifiedCommittedCheckpoint>& Out) const
{
    Out.Reset();
    TArray<FExperimentStoredCheckpoint> Ordered;
    const auto History = ReadHistory(Ordered);
    if (History != ECheckpointHistory::Verified) return History;
    const auto* Selected = DesiredCommit.IsValid() ? Ordered.FindByPredicate(
        [&](const auto& V) { return V.GetCommitId() == DesiredCommit; }) : &Ordered.Last();
    if (!Selected || (Ordered.Last().bTerminal && Selected != &Ordered.Last())) return ECheckpointHistory::Conflict;
    FExperimentStoredCheckpoint Value;
    const auto Status = ReadGeneration(CheckpointRoot / IdText(Selected->Checkpoint), Value);
    if (Status != ECheckpointHistory::Verified)
        return Status == ECheckpointHistory::Indeterminate ? Status : ECheckpointHistory::Conflict;
    if (Value.Manifest != Selected->Manifest) return ECheckpointHistory::Conflict;
    Out = FVerifiedCommittedCheckpoint(MoveTemp(Value));
    return ECheckpointHistory::Verified;
}

TOptional<FExperimentStoredCheckpoint> FExperimentCheckpointStore::Prepare(TArray<uint8> Payload, bool bTerminal,
                                                                          FGuid RecoverySource, FGuid FixedCommitId) const
{
    if (Payload.IsEmpty() || Payload.Num() > MaxPayload) return {};
    TArray<FExperimentStoredCheckpoint> Ordered;
    const auto History = ReadHistory(Ordered);
    if (History != ECheckpointHistory::Verified && History != ECheckpointHistory::Empty) return {};
    if ((!Ordered.IsEmpty() && Ordered.Last().bTerminal) || (RecoverySource.IsValid() &&
        !Ordered.ContainsByPredicate([&](const auto& V) { return V.GetCommitId() == RecoverySource; }))) return {};
    FExperimentStoredCheckpoint V;
    V.RunId = RunId;
    V.Serial = uint64(Ordered.Num()) + 1;
    if (!Ordered.IsEmpty()) V.Parent = Ordered.Last().Commit;
    V.RecoverySource = RecoverySource;
    if (FixedCommitId.IsValid() && Ordered.ContainsByPredicate(
        [&](const auto& Existing){ return Existing.GetCommitId() == FixedCommitId; })) return {};
    V.Commit = FixedCommitId.IsValid() ? FixedCommitId : FGuid::NewGuid();
    V.Checkpoint = FGuid::NewGuid();
    V.bTerminal = bTerminal;
    V.Payload = MoveTemp(Payload);
    V.Manifest = EncodeManifest(V);
    return V;
}

CommitEvidence FExperimentCheckpointStore::ProbeCommit(const FExperimentStoredCheckpoint& P) const
{
    if (!Lease || P.RunId != RunId || !P.Commit.IsValid() || !P.Checkpoint.IsValid()) return CommitEvidence::Conflict;
    TArray<FExperimentStoredCheckpoint> Ordered;
    const auto History = ReadHistory(Ordered);
    if (History == ECheckpointHistory::Indeterminate) return CommitEvidence::Indeterminate;
    if (History == ECheckpointHistory::Conflict) return CommitEvidence::Conflict;
    for (const auto& Existing : Ordered)
        if (Existing.Commit == P.Commit || Existing.Checkpoint == P.Checkpoint)
            return Existing.Manifest == P.Manifest
                ? CommitEvidence::Committed : CommitEvidence::Conflict;
    const FGuid Previous = Ordered.IsEmpty() ? FGuid{} : Ordered.Last().Commit;
    if (Previous != P.Parent || P.Serial != uint64(Ordered.Num()) + 1 || (!Ordered.IsEmpty() && Ordered.Last().bTerminal))
        return CommitEvidence::Conflict;
    return CommitEvidence::NotCommitted;
}

CommitEvidence FExperimentCheckpointStore::PublishOnce(const FExperimentStoredCheckpoint& P) const
{
    const auto Before = ProbeCommit(P);
    if (Before != CommitEvidence::NotCommitted) return Before;
    const FString Dir = CheckpointRoot / IdText(P.Checkpoint);
    if (!Files().CreateDirectoryTree(*Dir)) return ProbeCommit(P);
    const auto Bundle = CheckpointFiles::Publish(Dir / TEXT("bundle.bin"), P.Payload, MaxPayload);
    if (Bundle != CommitEvidence::Committed) return Bundle;
    const auto Manifest = CheckpointFiles::Publish(Dir / TEXT("commit.json"), P.Manifest, MaxManifest);
    return Manifest == CommitEvidence::Committed ? ProbeCommit(P) : Manifest;
}
