#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSessionCheckpointBindingTest, "UEgame.B02.Contracts.CheckpointBinding",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSessionCheckpointBindingTest::RunTest(const FString&)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
    Instance->InitializeStandalone();
    UWorld* World = Instance->GetWorld();
    auto* Adapter = Instance->GetSubsystem<UExperimentSubsystem>();
    auto* Owner = World->SpawnActor<AExperimentWorldDirector>();
    auto* Foreign = World->SpawnActor<AExperimentWorldDirector>();
    const auto Run = Adapter->BindWorld(Owner);
    const experiment::SessionCaptureKey Cut{Run, 0, 1};
    const experiment::SessionRestoreKey Restore{Cut, 1, 1};
    const auto Value = Adapter->CaptureSession(Owner, Cut);
    TestTrue(TEXT("Bound director captures initial cut"), Value.has_value());
    TestFalse(TEXT("Foreign director cannot capture"), Adapter->CaptureSession(Foreign, Cut).has_value());
    if (Value)
    {
        TestFalse(TEXT("Foreign director cannot install"), Adapter->InstallSessionRestore(Foreign, *Value, Restore));
        TestTrue(TEXT("Bound coordinator preflights"), Adapter->ValidateSessionRestore(Owner, *Value, Restore));
        TestTrue(TEXT("Bound coordinator installs paused"), Adapter->InstallSessionRestore(Owner, *Value, Restore));
        const experiment::WorldReadyFact Ready{Run, {1.0, 1.0}, Restore.generation};
        TestFalse(TEXT("Installed world remains paused"), Adapter->SubmitWorldReceipt(Owner, Ready).accepted);
        TestFalse(TEXT("Old generation cannot capture"), Adapter->CaptureSession(Owner, Cut).has_value());
        TestFalse(TEXT("Foreign director cannot activate"), Adapter->ActivateSessionRestore(Foreign, Restore).accepted);
        TestFalse(TEXT("Other continuation cannot activate"), Adapter->ActivateSessionRestore(Owner, {Cut,1,2}).accepted);
        TestTrue(TEXT("Matching continuation activates"), Adapter->ActivateSessionRestore(Owner, Restore).accepted);
        TestFalse(TEXT("Activation is consumed"), Adapter->ActivateSessionRestore(Owner, Restore).accepted);
        TestFalse(TEXT("Old callbacks retain their generation"), Adapter->NotifyBootstrapReady(Owner, Run));
        TestFalse(TEXT("New receipt needs the bound director"), Adapter->SubmitWorldReceipt(Foreign, Ready).accepted);
        TestTrue(TEXT("Rebound world can start"), Adapter->SubmitWorldReceipt(Owner, Ready).accepted);
        TestFalse(TEXT("Stale queued observation rejected"), Adapter->SubmitWorldReceipt(Owner,
            experiment::AftermathObservedFact{{Run, 1, {2,2}, 0}}).accepted);
        const auto Result = Adapter->SubmitWorldReceipt(Owner,
            experiment::AftermathObservedFact{{Run, 1, {2,2}, Restore.generation}});
        TestTrue(TEXT("New observation produces its snapshot request"), Result.accepted && Result.commands.size() == 1);
        if (Result.commands.size() == 1)
        {
            TestFalse(TEXT("Foreign director cannot consume"), Adapter->ConsumeWorldEffect(Foreign, Result.commands[0]));
            TestTrue(TEXT("Bound director consumes"), Adapter->ConsumeWorldEffect(Owner, Result.commands[0]));
            TestFalse(TEXT("Duplicate dispatch refused"), Adapter->ConsumeWorldEffect(Owner, Result.commands[0]));
        }
    }
    Adapter->UnbindWorld(Owner);
    TestFalse(TEXT("Unbound director cannot capture"), Adapter->CaptureSession(Owner, {Run,1,2}).has_value());
    Instance->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
