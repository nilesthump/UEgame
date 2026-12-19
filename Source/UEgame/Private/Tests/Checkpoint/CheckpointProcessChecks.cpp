#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Windows/WindowsHWrapper.h"

namespace
{
constexpr auto WriteCase=TEXT("UEgame.B12.Checkpoint.ProcessWrite");
constexpr auto ResumeCase=TEXT("UEgame.B12.Checkpoint.ProcessResume");
using State=EExperimentRecoveryState;

bool PlainPath(const FString& Path,bool bDirectory)
{
    const auto Native=FPlatformFileManager::Get().GetPlatformFile().ConvertToAbsolutePathForExternalAppForRead(*Path);
    const DWORD Attributes=::GetFileAttributesW(*Native);
    return Attributes!=INVALID_FILE_ATTRIBUTES && !(Attributes&FILE_ATTRIBUTE_REPARSE_POINT) &&
        (!!(Attributes&FILE_ATTRIBUTE_DIRECTORY)==bDirectory);
}
TSharedPtr<FJsonObject> ReadRecord(const FString& Path)
{
    FString Text;
    TSharedPtr<FJsonObject> Record;
    if (!PlainPath(Path,false) || IFileManager::Get().FileSize(*Path)>16384 ||
        !FFileHelper::LoadFileToString(Text,*Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Record)) return {};
    return Record;
}
bool FieldIs(const FJsonObject& Record,const TCHAR* Field,const FString& Expected)
{
    FString Value;
    return Record.TryGetStringField(Field,Value) && Value==Expected;
}
struct FProcessRequest
{
    FString Id,Directory,Data;
    bool Read()
    {
        FGuid Guid;
        if (!FParse::Value(FCommandLine::Get(),TEXT("ExperimentTestRun="),Id) ||
            !FGuid::ParseExact(Id,EGuidFormats::Digits,Guid) || !Guid.IsValid()) return false;
        Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
        for (const auto& Child : TArray<FString>{TEXT(".build"),TEXT("validation"),Id,TEXT("checkpoint-process")})
        {
            Directory/=Child;
            if (!PlainPath(Directory,true)) return false;
        }
        const auto Record=ReadRecord(Directory / TEXT("request.json"));
        int32 Schema{};
        Data=Directory / TEXT("data");
        return Record && Record->TryGetNumberField(TEXT("SchemaVersion"),Schema) && Schema==1 &&
            FieldIs(*Record,TEXT("ValidationRunId"),Id) && FieldIs(*Record,TEXT("WriteCase"),WriteCase) &&
            FieldIs(*Record,TEXT("ResumeCase"),ResumeCase);
    }
};
struct FProcessWorld
{
    UGameInstance* Instance=NewObject<UGameInstance>(GEngine);
    UExperimentSubsystem* Host{};
    AExperimentWorldDirector* Director{};
    UExperimentRecoveryCoordinator* Recovery{};
    FProcessWorld()
    {
        Instance->InitializeStandalone();
        Host=Instance->GetSubsystem<UExperimentSubsystem>();
    }
    void Close()
    {
        if (Director) Host->UnbindWorld(Director);
        Director=nullptr; Recovery=nullptr;
    }
    ~FProcessWorld()
    {
        Close();
        auto* World=Instance->GetWorld();
        Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
    }
    uint64 Open(const FString& Root,uint64 Run)
    {
        Director=Instance->GetWorld()->SpawnActor<AExperimentWorldDirector>();
        const uint64 Bound=Host->BindPersistentWorld(Director,Root,Run);
        Recovery=Host->GetRecoveryCoordinator();
        return Recovery ? Bound : 0;
    }
    bool PumpTo(State Wanted) const
    {
        for (int Step=0; Step<100 && Recovery->GetState()!=Wanted; ++Step)
        {
            if (Recovery->GetState()==State::RecoveryPaused || Recovery->GetState()==State::ExportPaused) return false;
            Host->PumpCheckpoint(Director);
        }
        return Recovery->GetState()==Wanted;
    }
};
bool ReadHead(const FProcessRequest& Request,uint64 Run,FCheckpointEnvelope& Point,FGuid& RecoverySource)
{
    FExperimentCheckpointStore Store;
    TOptional<FVerifiedCommittedCheckpoint> Source;
    if (!Store.AcquireExistingRunLease(Request.Data / TEXT("Runs"),Run) ||
        Store.LoadVerified({},Source)!=ECheckpointHistory::Verified || !Source || Source->Get().IsTerminal() ||
        !FExperimentSnapshotCodec::DecodeVerified(*Source,Point)) return false;
    RecoverySource=Source->Get().GetRecoverySource();
    return Point.Session.state.phase==experiment::ExperimentPhase::Rescue;
}
TSharedRef<FJsonObject> ProcessRecord(const FProcessRequest& Request,const TCHAR* Case,uint64 Run,FGuid Commit,uint64 Reserved)
{
    auto Record=MakeShared<FJsonObject>();
    Record->SetStringField(TEXT("ValidationRunId"),Request.Id);
    Record->SetStringField(TEXT("CaseId"),Case);
    Record->SetNumberField(TEXT("ProcessId"),FPlatformProcess::GetCurrentProcessId());
    Record->SetStringField(TEXT("RunId"),LexToString(Run));
    Record->SetStringField(TEXT("SourceCommitId"),Commit.ToString(EGuidFormats::Digits));
    Record->SetStringField(TEXT("ReservedGeneration"),LexToString(Reserved));
    return Record;
}
bool SaveReceipt(const FString& Path,const TSharedRef<FJsonObject>& Record)
{
    FString Text;
    return FJsonSerializer::Serialize(Record,TJsonWriterFactory<>::Create(&Text)) &&
        FFileHelper::SaveStringToFile(Text,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
            &IFileManager::Get(),FILEWRITE_NoReplaceExisting);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointProcessWrite,"UEgame.B12.Checkpoint.ProcessWrite",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCheckpointProcessWrite::RunTest(const FString&)
{
    FProcessRequest Request;
    if (!TestTrue(TEXT("Runner manifest names this isolated run and both process cases"),Request.Read())) return false;
    const FString Native=FPlatformFileManager::Get().GetPlatformFile().ConvertToAbsolutePathForExternalAppForWrite(*Request.Data);
    if (!TestTrue(TEXT("Writer claims a previously unused data directory"),::CreateDirectoryW(*Native,nullptr)!=0)) return false;
    FProcessWorld Game;
    const uint64 Run=Game.Open(Request.Data,0);
    if (!TestTrue(TEXT("Real session publishes a playable source"),Run && Game.PumpTo(State::Idle) &&
        Game.Host->NotifyBootstrapReady(Game.Director,Run) && Game.Recovery->RequestCheckpoint() &&
        Game.PumpTo(State::Idle))) return false;
    Game.Close();
    FCheckpointEnvelope Point;
    FGuid Previous;
    if (!TestTrue(TEXT("Playable source is independently decoded from the first process's disk"),
        ReadHead(Request,Run,Point,Previous) && !Previous.IsValid() && Point.Session.source.generation==0)) return false;
    if (!TestTrue(TEXT("First process begins a real restore of that source"),Game.Open(Request.Data,Run)==Run &&
        Game.Recovery->RequestRecovery() && Game.PumpTo(State::Restore))) return false;
    Game.Host->PumpCheckpoint(Game.Director);
    const auto View=Game.Host->View();
    if (!TestTrue(TEXT("The unpublished restore acquired a generation without enabling gameplay"),View &&
        View->recoveryGeneration>0 && !Game.Recovery->AllowsGameplay() && Game.Recovery->GetState()==State::Restore)) return false;
    const auto Record=ProcessRecord(Request,WriteCase,Run,Point.CommitId,View->recoveryGeneration);
    return TestTrue(TEXT("Write the first process's source and abandoned generation once"),
        SaveReceipt(Request.Directory / TEXT("write.json"),Record));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointProcessResume,"UEgame.B12.Checkpoint.ProcessResume",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCheckpointProcessResume::RunTest(const FString&)
{
    FProcessRequest Request;
    if (!TestTrue(TEXT("Runner owns this recovery directory"),Request.Read() && PlainPath(Request.Data,true))) return false;
    const auto Written=ReadRecord(Request.Directory / TEXT("write.json"));
    FString RunId,PreviousId,ReservedText;
    uint32 WriterPid{};
    uint64 Run{},Reserved{};
    FGuid Commit;
    if (!TestTrue(TEXT("Only a different writer process in this same validation run may supply the source"),
        Written && FieldIs(*Written,TEXT("ValidationRunId"),Request.Id) && FieldIs(*Written,TEXT("CaseId"),WriteCase) &&
        Written->TryGetNumberField(TEXT("ProcessId"),WriterPid) && WriterPid && WriterPid!=FPlatformProcess::GetCurrentProcessId() &&
        Written->TryGetStringField(TEXT("RunId"),RunId) && LexTryParseString(Run,*RunId) && Run && RunId==LexToString(Run) &&
        Written->TryGetStringField(TEXT("ReservedGeneration"),ReservedText) && LexTryParseString(Reserved,*ReservedText) &&
        Reserved && ReservedText==LexToString(Reserved) && Written->TryGetStringField(TEXT("SourceCommitId"),PreviousId) &&
        FGuid::ParseExact(PreviousId,EGuidFormats::Digits,Commit) && Commit.IsValid())) return false;
    FCheckpointEnvelope Before,After;
    FGuid Parent;
    if (!TestTrue(TEXT("The newest playable source is still the published source, with no abandoned continuation"),
        ReadHead(Request,Run,Before,Parent) && Before.CommitId==Commit && !Parent.IsValid() &&
        Before.Session.source.generation<Reserved)) return false;
    FProcessWorld Game;
    if (!TestTrue(TEXT("The new process commits its continuation before activating"),Game.Open(Request.Data,Run)==Run &&
        Game.Recovery->GetState()==State::AwaitingContinue && !Game.Recovery->AllowsGameplay() &&
        Game.Recovery->RequestRecovery() && Game.PumpTo(State::Activate) && !Game.Recovery->AllowsGameplay() &&
        Game.PumpTo(State::Idle) && Game.Recovery->AllowsGameplay())) return false;
    const auto View=Game.Host->View();
    if (!TestTrue(TEXT("Recovered controls belong to a fresh generation of the very same playable run"),
        View && View->runId==Run && View->phase==experiment::ExperimentPhase::Rescue &&
        View->recoveryGeneration>Reserved && !Game.Host->CaptureSession(Game.Director,{Run,Reserved,100}))) return false;
    const uint64 Active=View->recoveryGeneration;
    Game.Close();
    if (!TestTrue(TEXT("Disk confirms the exact lineage, re-anchored world time and unknown offline duration"),
        ReadHead(Request,Run,After,Parent) && Parent==Commit && After.LatestRecoverySource==Commit &&
        After.CommitId!=Commit && After.Session.source.generation==Active &&
        After.BranchClock.engineWorldSeconds==Before.BranchClock.engineWorldSeconds &&
        After.RecoveryTiming.recoveries==1 && After.RecoveryTiming.missingInterval)) return false;
    const auto Record=ProcessRecord(Request,ResumeCase,Run,Commit,Reserved);
    Record->SetNumberField(TEXT("WriterProcessId"),WriterPid);
    Record->SetStringField(TEXT("ActiveGeneration"),LexToString(Active));
    Record->SetStringField(TEXT("ContinuationCommitId"),After.CommitId.ToString(EGuidFormats::Digits));
    Record->SetBoolField(TEXT("Activated"),true);
    Record->SetBoolField(TEXT("TimingIncomplete"),After.RecoveryTiming.missingInterval);
    return TestTrue(TEXT("Write the second process's own activation and continuation receipt once"),
        SaveReceipt(Request.Directory / TEXT("resume.json"),Record));
}
#endif
