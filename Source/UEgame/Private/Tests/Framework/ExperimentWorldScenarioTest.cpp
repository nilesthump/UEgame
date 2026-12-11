#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformFileManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Components/TextRenderComponent.h"
#include "InputKeyEventArgs.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
const TCHAR* const InputCase = TEXT("B14.BootstrapViewportInput");
const TCHAR* const FileCase = TEXT("B14.IsolatedFileFailure");
// A dropped latent command cannot certify asynchronous cleanup for the next case.
bool bScenarioHostContaminated = false;

struct FScenarioRequest
{
    FString RunId;
    FString CaseId;
    FString DataRoot;
    FInputDeviceId Device = INPUTDEVICEID_NONE;
};

bool ReadRequest(FAutomationTestBase& Test, const FString& Id, UWorld*& World, FScenarioRequest& Out)
{
    FString RequestPath, ExpectedRun;
    if (!FParse::Value(FCommandLine::Get(), TEXT("ExperimentTestRequest="), RequestPath) ||
        !FParse::Value(FCommandLine::Get(), TEXT("ExperimentTestRun="), ExpectedRun) ||
        FPaths::IsRelative(RequestPath) || !FPaths::FileExists(RequestPath))
        return Test.TestTrue(TEXT("Explicit experiment test request and run are required"), false);

    FConfigFile Config;
    Config.Read(RequestPath);
    FString Map;
    FGuid Guid;
    if (!Config.GetString(TEXT("Scenario"), TEXT("TestRunId"), Out.RunId) ||
        Out.RunId != ExpectedRun || !FGuid::Parse(Out.RunId, Guid) || !Guid.IsValid() ||
        !Config.GetString(TEXT("Scenario"), TEXT("CaseId"), Out.CaseId) || Out.CaseId != Id ||
        !Config.GetString(TEXT("Scenario"), TEXT("Map"), Map) || Map != TEXT("B01Bootstrap"))
        return Test.TestTrue(TEXT("Request must identify the selected run, case and bootstrap map"), false);

    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType != EWorldType::Game || !Context.World()) continue;
        if (World) return Test.TestTrue(TEXT("Ambiguous target game world"), false);
        World = Context.World();
    }
    if (!World || World->GetMapName() != Map)
        return Test.TestTrue(TEXT("Requested game world is active"), false);

    if (Id == InputCase)
    {
        FString Device;
        int32 DeviceId = INDEX_NONE;
        if (!Config.GetString(TEXT("Scenario"), TEXT("DeviceId"), Device) ||
            !LexTryParseString(DeviceId, *Device) || DeviceId < 0 ||
            !FParse::Param(FCommandLine::Get(), TEXT("B01AftermathGraybox")) ||
            FParse::Param(FCommandLine::Get(), TEXT("B01RescueGraybox")))
            return Test.TestTrue(TEXT("Viewport case requires the aftermath fixture and a device ID"), false);
        Out.Device = FInputDeviceId::CreateFromInternalId(DeviceId);
    }
    // Only a fresh run-specific child of the supplied request directory is writable.
    Out.DataRoot = FPaths::Combine(FPaths::GetPath(RequestPath), TEXT("data-") + Guid.ToString(EGuidFormats::Digits));
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
#if PLATFORM_WINDOWS
    // A second worker using the same request must lose the claim, even if
    // both reach this point in the same frame.
    const FString Path = Files.ConvertToAbsolutePathForExternalAppForWrite(*Out.DataRoot);
    return Test.TestTrue(TEXT("Claim a fresh isolated test data root"), ::CreateDirectoryW(*Path, nullptr) != 0);
#else
    return Test.TestTrue(TEXT("Claim a fresh isolated test data root"),
        !Files.DirectoryExists(*Out.DataRoot) && Files.CreateDirectory(*Out.DataRoot));
#endif
}

bool CheckIsolatedFileFailures(const FString& Root)
{
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    const FString Stable = Root / TEXT("previous.bin");
    const FString Candidate = Root / TEXT("candidate.tmp");
    const FString ImpossibleTarget = Stable / TEXT("child.bin");
    // A real file in place of the parent directory makes open and publish fail
    // deterministically without changing any machine or player permissions.
    const TArray<uint8> Previous = {0x41, 0x12};
    const TArray<uint8> Next = {0xB1, 0x40, 0x02};
    if (!FFileHelper::SaveArrayToFile(Previous, *Stable) || !FFileHelper::SaveArrayToFile(Next, *Candidate))
        return false;
#if PLATFORM_WINDOWS
    // Exercise a real Win64 write failure after opening a valid handle. No disk
    // quotas or player save permissions need to change.
    const FString PhysicalPath = Files.ConvertToAbsolutePathForExternalAppForRead(*Stable);
    HANDLE ReadOnly = ::CreateFileW(*PhysicalPath, GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (ReadOnly == INVALID_HANDLE_VALUE) return false;
    DWORD Written = 0;
    const BOOL Wrote = ::WriteFile(ReadOnly, Next.GetData(), Next.Num(), &Written, nullptr);
    const DWORD WriteError = ::GetLastError();
    ::CloseHandle(ReadOnly);
    if (Wrote || Written != 0 || WriteError != ERROR_ACCESS_DENIED) return false;
#endif
    TUniquePtr<IFileHandle> UnexpectedWriter(Files.OpenWrite(*ImpossibleTarget));
    if (UnexpectedWriter || Files.MoveFile(*ImpossibleTarget, *Candidate)) return false;
    TArray<uint8> ReadBack;
    if (!FFileHelper::LoadFileToArray(ReadBack, *Stable) || ReadBack != Previous ||
        !FFileHelper::LoadFileToArray(ReadBack, *Candidate) || ReadBack != Next) return false;
    const FString Published = Root / TEXT("published.bin");
    return Files.MoveFile(*Published, *Candidate) && !Files.FileExists(*Candidate) &&
        FFileHelper::LoadFileToArray(ReadBack, *Published) && ReadBack == Next;
}

class FExperimentScenarioDriver
{
public:
    FExperimentScenarioDriver(UWorld* InWorld, FScenarioRequest InRequest)
        : World(InWorld), Request(MoveTemp(InRequest)), Deadline(FPlatformTime::Seconds() + 12.) {}

    ~FExperimentScenarioDriver()
    {
        if (!bCleanupComplete)
        {
            bScenarioHostContaminated = true;
            ReleaseInput();
        }
    }

    bool Begin()
    {
        if (!World.IsValid() || !World->GetGameInstance()) return false;
        Adapter = World->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        if (!Adapter.IsValid()) return false;
        const auto Initial = Adapter->View();
        if (!Initial.IsSet()) return false;
        Run = Initial->runId;
        RecoveryGeneration = Initial->recoveryGeneration;
        for (TActorIterator<AExperimentWorldDirector> It(World.Get()); It; ++It)
        {
            if (Director.IsValid()) return false;
            Director = *It;
        }
        Controller = World->GetFirstPlayerController();
        if (!HasWorldBinding()) return false;
        if (Request.CaseId == FileCase) return true;
        Viewport = World->GetGameViewport();
        return HasInputBinding() && Director->HasObservableAftermath() &&
            Initial->phase == experiment::ExperimentPhase::Rescue && !Controller->IsInputKeyDown(EKeys::E) &&
            FMath::IsNearlyZero(Controller->PlayerInput->GetRawKeyValue(EKeys::Gamepad_LeftX));
    }

    bool Pump(FString& Error)
    {
        if (!HasWorldBinding())
        {
            Error = TEXT("World, director, controller or experiment binding changed");
            return true;
        }
        if (FPlatformTime::Seconds() >= Deadline)
        {
            Error = TEXT("Timed out waiting for the viewport input and its world result");
            return true;
        }
        if (Request.CaseId == FileCase)
        {
            if (!CheckIsolatedFileFailures(Request.DataRoot)) Error = TEXT("Isolated file operations or byte verification failed");
            return true;
        }
        if (!HasInputBinding())
        {
            Error = TEXT("Viewport or local device binding changed");
            return true;
        }
        // Observe the bound state at this sample. Viewport input can dispatch
        // gameplay callbacks; their result belongs to a subsequent sample.
        const auto Current = Adapter->View();
        if (!Current.IsSet() || Current->runId != Run || Current->recoveryGeneration != RecoveryGeneration)
        {
            Error = TEXT("Experiment projection changed before the input sample");
            return true;
        }
        const auto* Feedback = Director->FindComponentByClass<UTextRenderComponent>();
        if (bObservedAxis && Current->phase == experiment::ExperimentPhase::Ended &&
            !Director->HasObservableAftermath() && Feedback &&
            Feedback->Text.ToString() == TEXT("B01 GRAYBOX: ended - child dead"))
            return true;
        if (!bPressed)
        {
            // B01 binds only E pressed. Releasing it during cleanup has no action.
            bPressed = true;
            SendKey(IE_Pressed);
        }
        if (!bObservedAxis)
        {
            bObservedAxis = bAxisHeld && FMath::IsNearlyEqual(
                Controller->PlayerInput->GetRawKeyValue(EKeys::Gamepad_LeftX), 0.625f);
            bAxisHeld = true;
            SendAxis(0.625f);
        }
        return false;
    }

    void BeginCleanup()
    {
        CleanupDeadline = FPlatformTime::Seconds() + 3.;
        ReleaseInput();
    }

    bool PumpCleanup(FString& Error)
    {
        if (Request.CaseId == InputCase && bInputSent)
        {
            if (!HasInputBinding() || Controller->IsInputKeyDown(EKeys::E) ||
                !FMath::IsNearlyZero(Controller->PlayerInput->GetRawKeyValue(EKeys::Gamepad_LeftX)))
            {
                if (FPlatformTime::Seconds() < CleanupDeadline) return false;
                Error = TEXT("Could not verify release and axis zero on the bound controller");
                bScenarioHostContaminated = true;
            }
        }
        bCleanupComplete = true;
        return true;
    }

    FString CaptureOutcome() const
    {
        return FString::Printf(TEXT("TestRunId=%s CaseId=%s ExperimentRun=%llu RecoveryGeneration=%llu DataRoot=%s"),
            *Request.RunId, *Request.CaseId, static_cast<unsigned long long>(Run),
            static_cast<unsigned long long>(RecoveryGeneration), *Request.DataRoot);
    }

private:
    bool HasWorldBinding() const
    {
        if (!Run || !World.IsValid() || !Director.IsValid() || !Controller.IsValid() ||
            Director->GetWorld() != World.Get() || World->GetFirstPlayerController() != Controller.Get() ||
            !Adapter.IsValid() || !Adapter->IsCurrentBinding(Director.Get(), Run)) return false;
        const auto Current = Adapter->View();
        return Current.IsSet() && Current->runId == Run && Current->recoveryGeneration == RecoveryGeneration;
    }
    bool HasInputBinding() const
    {
        return HasWorldBinding() && Viewport.IsValid() && Viewport->Viewport && World->GetGameViewport() == Viewport.Get() &&
            Controller->PlayerInput && Controller->GetLocalPlayer() &&
            GEngine->GetLocalPlayerFromInputDevice(Viewport.Get(), Request.Device) == Controller->GetLocalPlayer();
    }
    void SendKey(EInputEvent Event)
    {
        const auto Args = FInputKeyEventArgs::CreateSimulated(EKeys::E, Event, Event == IE_Pressed ? 1.f : 0.f,
            0, Request.Device, false, Viewport->Viewport);
        Viewport->InputKey(Args);
        bInputSent = true;
    }
    void SendAxis(float Value)
    {
        auto Args = FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftX, IE_Axis, Value, 1,
            Request.Device, false, Viewport->Viewport);
        Args.DeltaTime = World->GetDeltaSeconds();
        Viewport->InputAxis(Args);
    }
    void ReleaseInput()
    {
        if (!HasInputBinding()) return;
        if (bPressed) { SendKey(IE_Released); bPressed = false; }
        if (bAxisHeld) { SendAxis(0.f); bAxisHeld = false; }
    }
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UExperimentSubsystem> Adapter;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    FScenarioRequest Request;
    experiment::RunId Run = 0;
    uint64 RecoveryGeneration = 0;
    double Deadline;
    double CleanupDeadline = 0.;
    bool bPressed = false, bAxisHeld = false, bObservedAxis = false, bInputSent = false, bCleanupComplete = false;
};

class FRunExperimentScenarioCommand final : public IAutomationLatentCommand
{
public:
    FRunExperimentScenarioCommand(FAutomationTestBase& InTest, TUniquePtr<FExperimentScenarioDriver> InDriver)
        : Test(InTest), Driver(MoveTemp(InDriver)) {}
    bool Update() override
    {
        FString Error;
        if (!bCleanup)
        {
            if (!bStarted)
            {
                bStarted = true;
                if (!Driver->Begin()) Error = TEXT("Scenario could not bind the requested bootstrap world");
            }
            if (Error.IsEmpty() && !Driver->Pump(Error)) return false;
            if (!Error.IsEmpty()) Test.AddError(Error);
            Driver->BeginCleanup();
            bCleanup = true;
            return false;
        }
        if (!Driver->PumpCleanup(Error)) return false;
        if (!Error.IsEmpty()) Test.AddError(Error);
        Test.AddInfo(Driver->CaptureOutcome() + (Error.IsEmpty() ? TEXT(" Cleanup=Passed") : TEXT(" Cleanup=Failed")));
        return true;
    }
private:
    FAutomationTestBase& Test;
    TUniquePtr<FExperimentScenarioDriver> Driver;
    bool bStarted = false, bCleanup = false;
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FExperimentWorldScenarioTest, "UEgame.WorldScenario",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

void FExperimentWorldScenarioTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    for (const TCHAR* Id : {InputCase, FileCase}) { Names.Add(Id); Commands.Add(Id); }
}

bool FExperimentWorldScenarioTest::RunTest(const FString& Id)
{
    if (bScenarioHostContaminated || (Id != InputCase && Id != FileCase))
        return TestTrue(TEXT("Clean host and known scenario required"), false);
    FScenarioRequest Request;
    UWorld* World = nullptr;
    if (!ReadRequest(*this, Id, World, Request)) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FRunExperimentScenarioCommand(*this, MakeUnique<FExperimentScenarioDriver>(World, MoveTemp(Request))));
    return true;
}
#endif
