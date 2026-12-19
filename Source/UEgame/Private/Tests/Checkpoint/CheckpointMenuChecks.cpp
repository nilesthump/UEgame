#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/PlayerController.h"
#include "Layout/Children.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Tests/AutomationCommon.h"
#include "UI/Recovery/ExperimentRecoveryWidget.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
void VisibleActions(const TSharedRef<SWidget>& Node,TMap<FString,TSharedPtr<SButton>>& Actions)
{
    if (!Node->GetVisibility().IsVisible()) return;
    if (Node->GetType()==FName(TEXT("SButton")))
    {
        const auto Button=StaticCastSharedRef<SButton>(Node);
        const auto Content=Button->GetContent();
        if (Content->GetType()==FName(TEXT("STextBlock")))
            Actions.Add(StaticCastSharedRef<STextBlock>(Content)->GetText().ToString(),Button);
        return;
    }
    auto* Children=Node->GetChildren();
    for (int I=0; I<Children->Num(); ++I) VisibleActions(Children->GetChildAt(I),Actions);
}
struct FRunMenuWorld
{
    UGameInstance* Instance{};
    AExperimentWorldDirector* Director{};
    UExperimentSubsystem* Host{};
    UExperimentRecoveryWidget* Menu{};
    TSharedPtr<FSlateUser> User;
    TSharedPtr<SWidget> Previous;
    FString Data;
    uint64 Run{};
    bool bSentRefresh{};
    bool bFirstFault{}, bRecovered{}, bSecondFault{}, bArmedAgain{};
    bool PauseForLostCollision() const
    {
        auto* Root=Director->GetSpatialRoot();
        auto* Surface=Root ? Root->FindComponentByClass<UStaticMeshComponent>() : nullptr;
        auto* Recovery=Host->GetRecoveryCoordinator();
        if (!Surface || !Recovery || !Recovery->RequestCheckpoint()) return false;
        const auto Original=Surface->GetCollisionResponseToChannel(ECC_Pawn);
        Surface->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
        Host->PumpCheckpoint(Director);
        Surface->SetCollisionResponseToChannel(ECC_Pawn,Original);
        return Recovery->GetState()==EExperimentRecoveryState::RecoveryPaused;
    }
    bool ChooseAction(const TCHAR* Label) const
    {
        TMap<FString,TSharedPtr<SButton>> Actions;
        VisibleActions(Menu->TakeWidget(),Actions);
        const auto Button=Actions.FindRef(Label);
        if (!Button || !Button->IsEnabled()) return false;
        FSlateApplication::Get().SetUserFocus(User->GetUserIndex(),Button,EFocusCause::Navigation);
        if (User->GetFocusedWidget()!=Button) return false;
        Enter();
        return true;
    }
    bool AdvanceToPlayable() const
    {
        const auto* Recovery=Host->GetRecoveryCoordinator();
        if (!Recovery) return false;
        for (int I=0; I<100 && !Recovery->AllowsGameplay(); ++I) Host->PumpCheckpoint(Director);
        return Recovery->AllowsGameplay();
    }
    void Enter() const
    {
        const FKeyEvent Key(EKeys::Enter,FModifierKeysState(),User->GetUserIndex(),false,0,0);
        FSlateApplication::Get().ProcessKeyDownEvent(Key);
        FSlateApplication::Get().ProcessKeyUpEvent(Key);
    }
    ~FRunMenuWorld()
    {
        if (Menu) Menu->RemoveFromParent();
        if (Previous) FSlateApplication::Get().SetUserFocus(User->GetUserIndex(),Previous,EFocusCause::SetDirectly);
        Host->UnbindWorld(Director);
        auto* World=Instance->GetWorld();
        Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointMenuChecks,"UEgame.WorldScenario.B12.RunSelectionRefresh",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FCheckpointMenuChecks::RunTest(const FString&)
{
    UWorld* World=nullptr;
    for (const auto& Context:GEngine->GetWorldContexts()) if (Context.WorldType==EWorldType::Game) World=Context.World();
    auto* PC=World ? World->GetFirstPlayerController() : nullptr;
    auto* Player=PC ? PC->GetLocalPlayer() : nullptr;
    if (!TestTrue(TEXT("A local D3D12 viewport owns the selection page"),Player && Player->GetSlateUser())) return false;
    const auto Check=MakeShared<FRunMenuWorld>();
    Check->User=Player->GetSlateUser();
    Check->Previous=Check->User->GetFocusedWidget();
    Check->Data=FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir()) /
        TEXT("B12") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FString Runs=Check->Data / TEXT("Runs");
    Check->Instance=NewObject<UGameInstance>(GEngine);
    Check->Instance->InitializeStandalone();
    Check->Host=Check->Instance->GetSubsystem<UExperimentSubsystem>();
    Check->Director=Check->Instance->GetWorld()->SpawnActor<AExperimentWorldDirector>();
    Check->Run=Check->Host->BindPersistentWorld(Check->Director,Check->Data,0);
    auto* Recovery=Check->Host->GetRecoveryCoordinator();
    if (!TestTrue(TEXT("A live independent world owns a committed playable snapshot"),
        Check->Run && Check->AdvanceToPlayable() && Check->Host->NotifyBootstrapReady(Check->Director,Check->Run) &&
        Recovery->RequestCheckpoint() && Check->AdvanceToPlayable())) return false;
    TArray<FCheckpointRunEntry> Initial;
    if (!UExperimentRecoveryCoordinator::DiscoverRunSelection(Runs,Initial) || Initial.Num()!=1 ||
        Initial[0].History!=ECheckpointHistory::Indeterminate) return false;
    Check->Menu=CreateWidget<UExperimentRecoveryWidget>(PC);
    if (!Check->Menu || !Check->Menu->AddToPlayerScreen(60)) return false;
    const auto Chosen=MakeShared<uint64>(0);
    Check->Menu->ShowRunSelection(MoveTemp(Initial),[Chosen](uint64 Id){ *Chosen=Id; return true; },
        [Runs](TArray<FCheckpointRunEntry>& Current){ return UExperimentRecoveryCoordinator::DiscoverRunSelection(Runs,Current); });

    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,Check]()
    {
        TMap<FString,TSharedPtr<SButton>> Actions;
        VisibleActions(Check->Menu->TakeWidget(),Actions);
        const auto Unavailable=Actions.FindRef(TEXT("存档暂不可用  ")+LexToString(Check->Run));
        const auto NewRun=Actions.FindRef(TEXT("开始新的一轮"));
        const auto Refresh=Actions.FindRef(TEXT("重新检查存档"));
        if (!TestTrue(TEXT("The held historical run is visibly unavailable"),Unavailable && !Unavailable->IsEnabled()) ||
            !TestTrue(TEXT("Starting a new run and refreshing are visible enabled actions"),
                NewRun && NewRun->IsEnabled() && Refresh && Refresh->IsEnabled())) return true;
        Check->Host->UnbindWorld(Check->Director);
        FSlateApplication::Get().SetUserFocus(Check->User->GetUserIndex(),Refresh,EFocusCause::Navigation);
        if (!TestTrue(TEXT("The local user can focus the visible refresh action"),Check->User->GetFocusedWidget()==Refresh)) return true;
        Check->Enter();
        Check->bSentRefresh=true;
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,Check,Chosen,Runs]()
    {
        if (!Check->bSentRefresh) return true;
        TMap<FString,TSharedPtr<SButton>> Actions;
        VisibleActions(Check->Menu->TakeWidget(),Actions);
        const auto Continue=Actions.FindRef(TEXT("继续轮次  ")+LexToString(Check->Run));
        if (!TestTrue(TEXT("Keyboard refresh re-reads the lease and focuses the now playable run"),
            Continue && Continue->IsEnabled() && Check->User->GetFocusedWidget()==Continue)) return true;
        Check->Enter();
        if (!TestEqual(TEXT("The newly available saved run is selected"),*Chosen,Check->Run)) return true;
        Check->Director=Check->Instance->GetWorld()->SpawnActor<AExperimentWorldDirector>();
        if (!TestEqual(TEXT("The selected saved run can be rebound"),Check->Host->BindPersistentWorld(Check->Director,Check->Data,*Chosen),Check->Run))
            return true;
        const auto Active=Check->Host->GetRecoveryCoordinator();
        if (!TestTrue(TEXT("The selected saved run actually resumes its gameplay"),Active && Active->RequestRecovery() &&
            Check->AdvanceToPlayable() && Check->Host->View()->phase==experiment::ExperimentPhase::Rescue &&
            Check->Host->View()->recoveryGeneration>0)) return true;
        FExperimentCheckpointStore Incompatible;
        uint64 Other{};
        if (!TestTrue(TEXT("Reserve a second independent history"),Incompatible.ReserveNewRun(Runs,Other))) return true;
        const auto Unsupported=Incompatible.Prepare({1,2,3},false);
        if (!TestTrue(TEXT("An unrecognized payload has a complete file-level publication"),Unsupported &&
            Incompatible.PublishOnce(*Unsupported)==experiment::checkpoint::CommitEvidence::Committed)) return true;
        Incompatible.ReleaseRunLease();
        TArray<FCheckpointRunEntry> Inventory;
        TestTrue(TEXT("A byte-complete but incompatible bundle is unavailable in the run selection inventory"),
            UExperimentRecoveryCoordinator::DiscoverRunSelection(Runs,Inventory) && Inventory.ContainsByPredicate(
                [&](const auto& Entry){return Entry.Run==Other && Entry.History==ECheckpointHistory::Conflict;}));
        Check->Menu->Bind(Active);
        Check->bFirstFault=TestTrue(TEXT("The selected world pauses on a failed terrain proof"),Check->PauseForLostCollision());
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,Check]()
    {
        if (!Check->bFirstFault) return true;
        const uint64 Generation=Check->Host->View()->recoveryGeneration;
        if (!TestTrue(TEXT("A first click only arms the technical ending"),
            Check->ChooseAction(TEXT("结束故障轮次")) &&
            Check->Host->GetRecoveryCoordinator()->GetState()==EExperimentRecoveryState::RecoveryPaused &&
            Check->Host->View()->phase==experiment::ExperimentPhase::Rescue)) return true;
        Check->bRecovered=TestTrue(TEXT("Choosing recovery instead restores the selected playable world"),
            Check->ChooseAction(TEXT("继续或重试恢复")) && Check->AdvanceToPlayable() &&
            Check->Host->View()->recoveryGeneration>Generation &&
            Check->Host->View()->phase==experiment::ExperimentPhase::Rescue);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,Check]()
    {
        if (Check->bRecovered)
            Check->bSecondFault=TestTrue(TEXT("Another terrain fault opens the same menu again"),Check->PauseForLostCollision());
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,Check]()
    {
        if (!Check->bSecondFault) return true;
        Check->bArmedAgain=TestTrue(TEXT("The second fault requires a fresh confirmation and remains paused after one click"),
            Check->ChooseAction(TEXT("结束故障轮次")) &&
            Check->Host->GetRecoveryCoordinator()->GetState()==EExperimentRecoveryState::RecoveryPaused &&
            Check->Host->View()->phase==experiment::ExperimentPhase::Rescue);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,Check]()
    {
        if (!Check->bArmedAgain) return true;
        TestTrue(TEXT("Only the second explicit click can seal the new fault"),
            Check->ChooseAction(TEXT("确认以技术中止结束本轮")) &&
            Check->Host->GetRecoveryCoordinator()->GetState()==EExperimentRecoveryState::Capture &&
            Check->Host->View()->phase==experiment::ExperimentPhase::Ended);
        return true;
    }));
    return true;
}
#endif
