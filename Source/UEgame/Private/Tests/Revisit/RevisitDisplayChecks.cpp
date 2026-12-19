#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Revisit/RevisitConfig.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Tests/Revisit/RevisitTestPlayer.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevisitDisplayChecks,"UEgame.B10.World.DisplayAndSubtitles",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
using Method = experiment::RescueMethod;
using Slot = experiment::RevisitSlot;
struct FDisplayCase { Method Branch; Slot Role; };
constexpr FDisplayCase Cases[] = {
    {Method::Sword,Slot::Crowd}, {Method::Sword,Slot::Crowd}, {Method::Sword,Slot::Teacher},
    {Method::Magic,Slot::Crowd}, {Method::Magic,Slot::Teacher}, {Method::Mixed,Slot::Crowd},
    {Method::Mixed,Slot::Teacher}, {Method::Mixed,Slot::Nudge}
};

// Separate scene-card and subtitle draws. Never dispatch a Session fact or play a draft voice.
class FExerciseRevisitDisplay final : public IAutomationLatentCommand
{
public:
    FExerciseRevisitDisplay(FAutomationTestBase& InTest, AExperimentWorldDirector& InDirector)
        : Test(InTest), Director(&InDirector), Config(NewObject<URevisitConfig>(&InDirector)),
          Layout(NewObject<URevisitLayoutComponent>(&InDirector)),
          Presentation(NewObject<URevisitPresentationComponent>(&InDirector))
    {
        Layout->RegisterComponent();
        Presentation->RegisterComponent();
    }

    ~FExerciseRevisitDisplay()
    {
        if (Controller.IsValid() && Player.IsValid())
        {
            Player->SetActorTransform(OriginalPose,false,nullptr,ETeleportType::TeleportPhysics);
            Controller->SetControlRotation(OriginalView);
        }
        Presentation->CancelPresentation();
        Presentation->DestroyComponent();
        Layout->ResetLayout();
        Layout->DestroyComponent();
    }

    bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (!Director.IsValid() || Now > Deadline)
            return Error(TEXT("Lost world or timed out waiting for the visible game viewport"));
        auto* World = Director->GetWorld();
        if (!World || !World->GetGameInstance()) return Error(TEXT("Missing GameInstance"));
        auto* Host = World->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* Root = Director->GetSpatialRoot();
        if (!Root || !Host || !Host->View() || !Host->SampleBranchClock()) return false;
        const auto State = *Host->View();
        if (!Host->AllowsGameplay() || !FRevisitViewport::Capture(World).Viewport)
        {
            if (Step >= 5)
            {
                Test.AddInfo(TEXT("Interrupted display: restart this line from the beginning with a fresh generation"));
                Presentation->CancelSegment();
                Step = 4;
            }
            return false;
        }
        if (Step == 0)
        {
            if (!Config->ImportSource(true) || !Config->ValidateContentSet() || Config->ImportSource(true))
                return Error(TEXT("CSV import or one-time source binding failed"));
            const auto Target = FRevisitViewport::Capture(World);
            FRevisitLine Probe;
            Probe.Speaker = TEXT("Layout");
            Probe.Body = FText::AsCultureInvariant(TEXT("LongWordWithoutSpacesJustToCheckAutomaticWrapping!"));
            if (!URevisitDialogueWidget::CanFit(Probe,Target,true))
                return Error(TEXT("Unbroken English cannot wrap"));
            Probe.Body = FText::AsCultureInvariant(FString::ChrN(512,TCHAR(0x3002)));
            if (URevisitDialogueWidget::CanFit(Probe,Target,true))
                return Error(TEXT("An oversized punctuation group cannot be admitted"));
            Controller = Cast<AExperimentPlayerController>(World->GetFirstPlayerController());
            if (!Controller.IsValid() || !Controller->IsPlayerControlReady()) return Error(TEXT("Missing local player"));
            Player = Controller->GetPawn();
            OriginalPose = Player->GetActorTransform();
            OriginalView = Controller->GetControlRotation();
            Step = 1;
        }
        const auto& Item = Cases[Index];
        const auto* Line = Config->Resolve(Item.Branch,Item.Role);
        const auto Tag = experiment::RevisitRules::Describe(Item.Branch,Item.Role);
        if (!Line || !Tag) return Error(TEXT("Missing route binding"));
        if (Step == 1)
        {
            if (Index && Cases[Index-1].Branch == Item.Branch) Step = 4;
            else
            {
                ++Token;
                if (!Presentation->BeginCover(Token,Token) || Presentation->IsCovered(Token,Token))
                    return Error(TEXT("Cover started incorrectly or credited before paint"));
                Step = 2;
            }
            return false;
        }
        if (Step == 2)
        {
            if (!Presentation->IsCovered(Token,Token)) return false;
            if (Presentation->IsCovered(Token,Token+1)) return Error(TEXT("Stale cover proof"));
            Layout->ResetLayout();
            const FRevisitLayoutJob Job{State.runId,Token,2,State.recoveryGeneration,Token,40,101,102,Item.Branch};
            if (!Layout->PrepareLayout(Job,*Root,*Config) || !Presentation->ValidateLayout(*Config,Item.Branch))
                return Error(TEXT("Cannot prepare route on the live spherical ground or fit its lines"));
            TArray<FSphericalObstacleUpdate> Geometry;
            if (!Layout->AppendObstacles(Geometry) || Geometry.Num()!=2 || !Geometry[0].Source || !Geometry[1].Source)
                return Error(TEXT("Missing participant contact proxies"));
            if (!Presentation->BeginReveal(Token,Token)) return Error(TEXT("Could not begin reveal"));
            Step = 3;
            return false;
        }
        const auto* Scene = Layout->CapturePreparedLayout();
        if (!Scene || Scene->Job.Branch != Item.Branch || !Controller.IsValid()) return Error(TEXT("Layout changed"));
        const bool bCrowd = Item.Role == Slot::Crowd;
        const auto& Person = bCrowd ? Scene->Crowd : Scene->Teacher;

        if (Step == 3)
        {
            if (!Presentation->IsRevealed(Token,Token)) return false;
            Presentation->CancelPresentation();
            Step = 4;
        }
        if (Step == 4)
        {
            if (!RevisitTest::Face(*Controller.Get(),*Root,*Scene,Item.Role,Item.Role == Slot::Nudge ? 5.6 : 2.45))
                return Error(TEXT("Could not position the possessed pawn"));
            if (!Presentation->ShowDisplayForInspection(*Line) || Presentation->HasSegment())
                return Error(TEXT("Independent display did not start"));
            Test.AddInfo(FString::Printf(TEXT("B10 controlled scene %s speaker=%s scene=%s status=%s revision=%llu"),
                *Line->Id,*Line->Speaker,*Line->Scene,*Line->Status,Line->Revision));
            StableAfter = Now+.3;
            Step = 5;
            return false;
        }
        if (Step == 5)
        {
            if (Now < StableAfter || !Presentation->IsDisplayPainted()) return false;
            Screenshot(TEXT("Display"),*Line);
            Step = 6;
            return false;
        }
        if (Step == 6)
        {
            if (GFrameCounter <= ShotFrame+2 || FScreenshotRequest::IsScreenshotRequested()) return false;
            Presentation->CancelSegment();
            const auto View = Presentation->CaptureViewportGeneration();
            JobToRead = {{State.runId,Scene->Job.Epoch,State.recoveryGeneration,Person.Entity,Person.Revision,
                1,View,std::string(Tag->scene),std::string(Tag->segment),Line->Revision,++Generation},
                Tag->keyContent,experiment::media::DeliveryMode::TextOnlyChosen,1,Line->MinimumSeconds,{},0.};
            if (!Presentation->PresentSegment(JobToRead,*Line,nullptr) || Presentation->IsDisplayPainted() ||
                Presentation->PresentSegment(JobToRead,*Line,nullptr)) return Error(TEXT("Single-channel admission failed"));
            Step = 7;
            return false;
        }
        if (Step == 7 || Step == 8)
        {
            const auto Sample = Presentation->CapturePresentationSample();
            if (!Sample) return false;
            if (Sample->Text.key != JobToRead.key || Sample->Voice || !Sample->Text.fullTextReadable)
                return Error(TEXT("Subtitle lost viewport, identity or uninterrupted paint"));
            const auto Receipt = experiment::media::EvaluatePresentation(JobToRead,Sample->Text,Sample->Voice);
            if (Step == 7)
            {
                if (Receipt.outcome != experiment::media::PresentationOutcome::Pending)
                    return Error(TEXT("First painted frame must not complete"));
                Screenshot(TEXT("Subtitle"),*Line);
                Step = 8;
            }
            if (Receipt.outcome == experiment::media::PresentationOutcome::Pending) return false;
            if (Receipt.outcome != experiment::media::PresentationOutcome::Complete ||
                Sample->Text.sampledAt-Sample->Text.continuousFrom < Line->MinimumSeconds)
                return Error(TEXT("Read duration or text evidence invalid"));
            Test.AddInfo(FString::Printf(TEXT("B10 %s uninterrupted subtitle %.3fs, required %.3fs"),
                *Line->Id,Sample->Text.sampledAt-Sample->Text.continuousFrom,Line->MinimumSeconds));
            Presentation->CancelSegment();
            if (Presentation->HasSegment() || Presentation->CapturePresentationSample())
                return Error(TEXT("Subtitle survived cancellation"));
            if (++Index == UE_ARRAY_COUNT(Cases)) return true;
            Step = 1;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TStrongObjectPtr<URevisitConfig> Config;
    TStrongObjectPtr<URevisitLayoutComponent> Layout;
    TStrongObjectPtr<URevisitPresentationComponent> Presentation;
    TWeakObjectPtr<AExperimentPlayerController> Controller;
    TWeakObjectPtr<APawn> Player;
    FTransform OriginalPose;
    FRotator OriginalView;
    experiment::media::MediaJob JobToRead;
    double StableAfter{}, Deadline = FPlatformTime::Seconds()+115.;
    uint64 Token{}, ShotFrame{}, Generation{};
    int32 Step{}, Index{};

    bool Error(const TCHAR* Message)
    {
        Test.AddError(FString::Printf(TEXT("B10 case=%d step=%d: %s"),Index,Step,Message));
        return true;
    }
    void Screenshot(const TCHAR* Layer, const FRevisitLine& Line)
    {
        const FString Prefix = FString::Printf(TEXT("B10_%02d_%s_%s"),Index+1,*Line.Id,Layer);
        FScreenshotRequest::RequestScreenshot(Prefix,true,true);
        ShotFrame = GFrameCounter;
    }
};
}

bool FRevisitDisplayChecks::RunTest(const FString&)
{
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (!World || Context.WorldType != EWorldType::Game) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World); It; ++It)
        {
            RevisitTest::RestoreLocalWindow(*World);
            ADD_LATENT_AUTOMATION_COMMAND(FExerciseRevisitDisplay(*this,**It));
            return true;
        }
    }
    AddError(TEXT("Missing B10 game world or Director"));
    return false;
}
#endif
