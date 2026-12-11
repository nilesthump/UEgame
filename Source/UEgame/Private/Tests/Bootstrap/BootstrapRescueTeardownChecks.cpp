#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "ExperimentAdapter/BootstrapMarker.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UObjectGlobals.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBootstrapRescueTeardownChecks, "UEgame.WorldScenario.B01.RescueTeardown",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FBootstrapRescueTeardownChecks::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    if (!TestNotNull(TEXT("live game world"), World)) return false;
    auto* Adapter = World->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
    AExperimentWorldDirector* Director = nullptr;
    for (TActorIterator<AExperimentWorldDirector> It(World); It; ++It) Director = *It;
    if (!TestNotNull(TEXT("adapter"), Adapter) || !TestNotNull(TEXT("director"), Director)) return false;
    const auto Before = Adapter->View();
    if (!TestTrue(TEXT("session exists"), Before.IsSet())) return false;
    if (!TestTrue(TEXT("teardown starts before observation"),
        Before->phase == experiment::ExperimentPhase::Rescue && Director->HasObservableAftermath())) return false;
    const auto OldRun = Before->runId;
    const FTransform Transform = Director->GetActorTransform();
    // Spawn into a running world so the competing actor executes its real BeginPlay.
    auto* Duplicate = World->SpawnActor<AExperimentWorldDirector>(AExperimentWorldDirector::StaticClass(), Transform);
    if (!TestNotNull(TEXT("second director spawned during active rescue"), Duplicate)) return false;
    TestTrue(TEXT("rejected director shows no feedback"), Duplicate->IsHidden());
    TestNull(TEXT("rejected director has no input component"), Duplicate->FindComponentByClass<UInputComponent>());
    int32 ActiveMarkers = 0;
    for (TActorIterator<ABootstrapMarker> It(World); It; ++It) ++ActiveMarkers;
    TestEqual(TEXT("competing BeginPlay creates no extra participants"), ActiveMarkers, 7);
    TestTrue(TEXT("original binding survives competing BeginPlay"), Adapter->IsCurrentBinding(Director, OldRun));
    if (!TestTrue(TEXT("remove rejected director"), World->DestroyActor(Duplicate))) return false;
    TestTrue(TEXT("rejected director cleanup leaves original binding intact"), Adapter->IsCurrentBinding(Director, OldRun));
    const TWeakObjectPtr<AExperimentWorldDirector> OldDirector(Director);
    TArray<TWeakObjectPtr<ABootstrapMarker>> OldMarkers;
    for (TActorIterator<ABootstrapMarker> It(World); It; ++It) OldMarkers.Add(*It);
    TestEqual(TEXT("seven initial markers"), OldMarkers.Num(), 7);
    if (!TestTrue(TEXT("destroy active Rescue director"), World->DestroyActor(Director))) return false;
    TestFalse(TEXT("destroyed Rescue binding rejected"), Adapter->IsCurrentBinding(Director, OldRun));
    TestFalse(TEXT("late ready before GC rejected"), Adapter->NotifyBootstrapReady(Director, OldRun));
    TestFalse(TEXT("late observation before GC rejected"), Adapter->ObserveBootstrapAftermath(Director, OldRun));
    TestTrue(TEXT("teardown does not invent a terminal result"), Adapter->View()->phase == experiment::ExperimentPhase::Rescue);

    const TWeakObjectPtr<UWorld> WeakWorld(World);
    const TWeakObjectPtr<UExperimentSubsystem> WeakAdapter(Adapter);
    // Leave the destruction stack before a full collection. Never retain a raw actor across GC.
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.1f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakWorld, WeakAdapter, OldDirector, OldMarkers, OldRun, Transform]()
    {
        CollectGarbage(RF_NoFlags, true);
        if (!TestTrue(TEXT("world and subsystem survive collection"), WeakWorld.IsValid() && WeakAdapter.IsValid())) return true;
        TestNull(TEXT("old director actually collected"), OldDirector.GetEvenIfUnreachable());
        for (const auto& Marker : OldMarkers)
            TestNull(TEXT("old owned marker actually collected"), Marker.GetEvenIfUnreachable());
        auto* CurrentAdapter = WeakAdapter.Get();
        // Model a delayed callback resolving its weak sender after GC, never a dangling UObject pointer.
        TestFalse(TEXT("collected sender cannot ready"), CurrentAdapter->NotifyBootstrapReady(OldDirector.Get(), OldRun));
        TestFalse(TEXT("collected sender cannot observe"), CurrentAdapter->ObserveBootstrapAftermath(OldDirector.Get(), OldRun));
        auto* Replacement = WeakWorld->SpawnActor<AExperimentWorldDirector>(AExperimentWorldDirector::StaticClass(), Transform);
        if (!TestNotNull(TEXT("replacement spawned after GC"), Replacement)) return true;
        const auto After = CurrentAdapter->View();
        if (!TestTrue(TEXT("replacement projection exists"), After.IsSet())) return true;
        TestTrue(TEXT("new round is ready Rescue"), After->runId > OldRun && After->worldStartedAt.has_value() &&
            After->phase == experiment::ExperimentPhase::Rescue);
        TestFalse(TEXT("old run cannot ready new actor"), CurrentAdapter->NotifyBootstrapReady(Replacement, OldRun));
        TestFalse(TEXT("old run cannot observe new actor"), CurrentAdapter->ObserveBootstrapAftermath(Replacement, OldRun));
        TestFalse(TEXT("collected sender cannot ready replacement"), CurrentAdapter->NotifyBootstrapReady(OldDirector.Get(), OldRun));
        TestFalse(TEXT("collected sender cannot observe replacement"), CurrentAdapter->ObserveBootstrapAftermath(OldDirector.Get(), OldRun));
        TestTrue(TEXT("late callbacks preserve new Rescue phase"), CurrentAdapter->View()->phase == experiment::ExperimentPhase::Rescue);
        CurrentAdapter->UnbindWorld(OldDirector.Get());
        TestTrue(TEXT("late collected sender unbind preserves new round"), CurrentAdapter->IsCurrentBinding(Replacement, After->runId));
        int32 Directors = 0, Markers = 0;
        for (TActorIterator<AExperimentWorldDirector> It(WeakWorld.Get()); It; ++It) ++Directors;
        for (TActorIterator<ABootstrapMarker> It(WeakWorld.Get()); It; ++It) ++Markers;
        TestEqual(TEXT("one replacement director"), Directors, 1);
        TestEqual(TEXT("only seven replacement markers"), Markers, 7);
        TestTrue(TEXT("replacement can complete its own observation"), CurrentAdapter->ObserveBootstrapAftermath(Replacement, After->runId));
        TestTrue(TEXT("only replacement round ends"), CurrentAdapter->View()->runId == After->runId &&
            CurrentAdapter->View()->phase == experiment::ExperimentPhase::Ended);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBootstrapDelayedReadinessChecks, "UEgame.WorldScenario.B01.DelayedReadiness",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FBootstrapDelayedReadinessChecks::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    if (!TestNotNull(TEXT("live world"), World)) return false;
    TActorIterator<AExperimentWorldDirector> Actors(World);
    auto* Adapter = World->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
    if (!TestTrue(TEXT("active aftermath fixture"), Actors && (*Actors)->HasObservableAftermath() && Adapter))
        return false;
    const auto Transform = (*Actors)->GetActorTransform();
    if (!TestTrue(TEXT("retire initial director"), World->DestroyActor(*Actors))) return false;
    TWeakObjectPtr<ABootstrapMarker> HeldMarker;
    const auto Handler = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([&HeldMarker](AActor* Actor)
    {
        auto* Marker = Cast<ABootstrapMarker>(Actor);
        if (!HeldMarker.IsValid() && Marker)
        {
            HeldMarker = Marker;
            Marker->GetRootComponent()->UnregisterComponent();
        }
    }));
    auto* Director = World->SpawnActor<AExperimentWorldDirector>(AExperimentWorldDirector::StaticClass(), Transform);
    World->RemoveOnActorSpawnedHandler(Handler);
    if (!TestTrue(TEXT("one participant held before ready"), Director && HeldMarker.IsValid() && !HeldMarker->IsReady()))
        return false;
    const auto Run = Adapter->View()->runId;
    const TWeakObjectPtr<AExperimentWorldDirector> WeakDirector(Director);
    const TWeakObjectPtr<UExperimentSubsystem> WeakAdapter(Adapter);
    auto StillPreparing = [this, WeakAdapter, WeakDirector, Run]()
    {
        if (!TestTrue(TEXT("waiting round still bound"), WeakAdapter.IsValid() && WeakDirector.IsValid() &&
            WeakAdapter->IsCurrentBinding(WeakDirector.Get(), Run))) return false;
        const auto View = WeakAdapter->View();
        return TestTrue(TEXT("no premature clock or Rescue phase"), View.IsSet() &&
            View->phase == experiment::ExperimentPhase::Preparing && !View->worldStartedAt.has_value()) &&
            TestFalse(TEXT("incomplete assembly cannot report ready"),
                WeakAdapter->NotifyBootstrapReady(WeakDirector.Get(), Run));
    };
    if (!StillPreparing()) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakDirector, HeldMarker, StillPreparing]()
    {
        if (!StillPreparing() || !TestTrue(TEXT("held marker survived retries"), HeldMarker.IsValid())) return true;
        // Restore the participant while the input component is temporarily unregistered.
        WeakDirector->CreateInputComponent(UInputComponent::StaticClass());
        auto* Input = WeakDirector->FindComponentByClass<UInputComponent>();
        if (!TestNotNull(TEXT("real input component"), Input)) return true;
        Input->UnregisterComponent();
        HeldMarker->GetRootComponent()->RegisterComponent();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakDirector, HeldMarker, StillPreparing]()
    {
        if (!StillPreparing() || !TestTrue(TEXT("participant now ready"), HeldMarker.IsValid() && HeldMarker->IsReady()))
            return true;
        auto* Input = WeakDirector->FindComponentByClass<UInputComponent>();
        if (TestNotNull(TEXT("input retained while unavailable"), Input)) Input->RegisterComponent();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakAdapter, WeakDirector, Run]()
    {
        if (!TestTrue(TEXT("same binding after recovery"), WeakDirector.IsValid() && WeakAdapter.IsValid() &&
            WeakAdapter->IsCurrentBinding(WeakDirector.Get(), Run))) return true;
        const auto View = WeakAdapter->View();
        TestTrue(TEXT("world starts after actual registration"), View.IsSet() && View->worldStartedAt.has_value() &&
            View->phase == experiment::ExperimentPhase::Rescue);
        TestFalse(TEXT("ready commits once"), WeakAdapter->NotifyBootstrapReady(WeakDirector.Get(), Run));
        int32 Markers = 0;
        for (TActorIterator<ABootstrapMarker> It(WeakDirector->GetWorld()); It; ++It) ++Markers;
        TestEqual(TEXT("no duplicate participants on retry"), Markers, 7);
        auto* Input = WeakDirector->FindComponentByClass<UInputComponent>();
        auto* Controller = WeakDirector->GetWorld()->GetFirstPlayerController();
        if (TestTrue(TEXT("restored input on local input stack"), Controller && Input && Controller->IsInputComponentInStack(Input)))
        {
            int32 Observations = 0;
            for (const auto& Key : Input->KeyBindings)
                if (Key.Chord.Key == EKeys::E && Key.KeyEvent == IE_Pressed) ++Observations;
            TestEqual(TEXT("one observation key binding"), Observations, 1);
        }
        return true;
    }));
    return true;
}
#endif
