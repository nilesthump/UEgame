#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Revisit/RevisitTestPlayer.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "Revisit/RevisitConfig.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevisitNarrativeChecks,"UEgame.B10.World.NarrativeDelivery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
using namespace experiment;

class FPlayRevisit final : public IAutomationLatentCommand
{
public:
    FPlayRevisit(FAutomationTestBase& InTest,AExperimentWorldDirector& InDirector)
        : Test(InTest), Director(&InDirector), Host(InDirector.GetGameInstance()->GetSubsystem<UExperimentSubsystem>()),
          Player(Cast<AExperimentPlayerController>(InDirector.GetWorld()->GetFirstPlayerController())) {}
    ~FPlayRevisit()
    {
        if (Step && Director.IsValid())
        {
            Director->GetNarrative()->ResetNarrative();
            Director->GetPresentation()->CancelPresentation();
            if (Player.IsValid()) Player->SetPlayerInputBlocked(false);
        }
    }

    bool Update() override
    {
        if (!Host.IsValid() || !Director.IsValid() || !Player.IsValid() || FPlatformTime::Seconds()>Deadline)
            return Fail(TEXT("Lost the player, timed out or lost the game binding"));
        const auto State = Host->View();
        if (!State || !Host->SampleBranchClock() || !Host->AllowsGameplay()) return false;
        auto* D = Director.Get();
        auto* PC = Player.Get();
        auto* Layout = D->GetRevisitLayout();
        auto* UI = D->GetPresentation();
        auto* Story = D->GetNarrative();
        auto* Nav = D->GetWorldNavigation();
        auto* Root = D->GetSpatialRoot();
        auto* Config = D->GetRevisitContent();
        if (!Config || !Config->ValidateContentSet()) return Fail(TEXT("Run with -ExperimentRevisitDraft and a valid test run"));
        if (!Root || !Nav || !Layout || !UI || !Story) return Fail(TEXT("Missing Director components"));
        if (!Step)
        {
            if (State->phase != ExperimentPhase::Rescue || !PC->HasGameplayControl() ||
                !FRevisitViewport::Capture(PC->GetWorld()).Viewport) return false;
            Run = State->runId;
            Generation = State->recoveryGeneration;
            if (!StartControlledRescue() || !UI->BeginCover(Token,1) || UI->IsCovered(Token,1) ||
                Layout->CapturePreparedLayout()) return Fail(TEXT("Cover must precede world modification"));
            PC->SetPlayerInputBlocked(true);
            Step = 1;
            return false;
        }
        if (Step == 1)
        {
            if (!UI->IsCovered(Token,1)) return false;
            const auto Branch = Host->LockedRescueMethod(D,Run);
            if (!Branch || *Branch != RescueMethod::Mixed) return Fail(TEXT("Locked route did not survive settlement"));
            const FRevisitLayoutJob Job{Run,Token,2,Generation,9,22,531,532,*Branch};
            TArray<FSphericalObstacleUpdate> Obstacles;
            FCheckpointWorldInventory BeforeBuild;
            if (!Layout->PrepareLayout(Job,*Root,*Config) || !Layout->AppendObstacles(Obstacles) ||
                Story->GetCheckpointParticipant().AppendInventory(ExperimentPhase::Revisit,nullptr,BeforeBuild) ||
                !Nav->ApplyGeometry(Nav->GetBinding(),Obstacles)) return Fail(TEXT("Cannot publish Revisit geometry"));
            Step = 2;
            return false;
        }
        const auto* Scene = Layout->CapturePreparedLayout();
        if (!Scene) return Fail(TEXT("Live role binding disappeared"));
        if (Step == 2)
        {
            if (Nav->GetBuildStatus() == ESphericalNavResult::PendingBuild) return false;
            FCheckpointWorldInventory AfterBuild;
            if (!Story->GetCheckpointParticipant().AppendInventory(ExperimentPhase::Revisit,nullptr,AfterBuild) ||
                !UI->IsCovered(Token,1) || Nav->GetBuildStatus() != ESphericalNavResult::Ready ||
                !Nav->MatchesObstacle(531,9,9,9) || !Nav->MatchesObstacle(532,9,9,9) ||
                !UI->ValidateLayout(*Config,Scene->Job.Branch)) return Fail(TEXT("Live cover, content or navigation proof invalid"));
            // This fixture supplies the settled environment fact. It makes no A09 simulation claim.
            if (!Ready(SkipMilestone::EnvironmentSettled) || !Ready(SkipMilestone::TownPrepared) ||
                !UI->BeginReveal(Token,1)) return Fail(TEXT("Skip jobs rejected"));
            Step = 3;
            return false;
        }
        if (Step == 3)
        {
            if (!UI->IsRevealed(Token,1)) return false;
            const auto Effects = Host->SubmitWorldReceipt(D,SkipReadyReceipt{Context(),Token,SkipMilestone::TransitionFinished});
            if (!Effects.accepted || Effects.commands.size()!=1 || Effects.commands.front().kind != EffectKind::RestoreControl ||
                !Host->ConsumeWorldEffect(D,Effects.commands.front())) return Fail(TEXT("Expected a single restore request"));
            PC->SetPlayerInputBlocked(false);
            if (!PC->IsPlayerControlReady() || PC->IsMoveInputIgnored() || PC->IsLookInputIgnored() ||
                !Host->SubmitWorldReceipt(D,ControlRestoredReceipt{Context(),Token}).accepted ||
                !PC->HasGameplayControl()) return Fail(TEXT("Player, camera or control restoration invalid"));
            if (!Story->BindRevisit(*Layout,*UI,nullptr,[this](const media::MediaJob& Job,ExperimentMoment Moment)
                { Deliver(Job,Moment); })) return Fail(TEXT("Could not bind the single live channel"));
            if (!RevisitTest::Face(*PC,*Root,*Scene,RevisitSlot::Teacher,2.3,true))
                return Fail(TEXT("Cannot approach the teacher"));
            Step = 4;
            return false;
        }
        Story->AdvanceNarrative();
        const auto* Active = Story->CurrentSegment();
        const auto At = [&](RevisitSlot Slot)
        {
            return Active && Active->slot == Slot && Active->media.mode == media::DeliveryMode::TextFallback;
        };
        if (Step == 4)
        {
            if (!At(RevisitSlot::Teacher)) return false;
            FirstGeneration = Active->media.key.playbackGeneration;
            if (FirstGeneration < 2 || Count || !PC->HasGameplayControl() ||
                !RevisitTest::Face(*PC,*Root,*Scene,RevisitSlot::Teacher,5.5,true))
                return Fail(TEXT("Fallback or in-dialogue movement invalid"));
            Step = 5;
        }
        else if (Step == 5)
        {
            if (!At(RevisitSlot::Nudge)) return false;
            if (Active->media.keyContent || Active->media.key.playbackGeneration <= FirstGeneration ||
                Count || State->teacherRecallDelivered) return Fail(TEXT("Nudge inherited credit or stale generation"));
            Step = 6;
        }
        else if (Step == 6)
        {
            if (Active) return false;
            if (Count || State->teacherRecallDelivered || State->crowdContentDelivered ||
                !RevisitTest::Face(*PC,*Root,*Scene,RevisitSlot::Crowd,2.4))
                return Fail(TEXT("Optional fragment reported progress or crowd inaccessible"));
            Step = 7;
        }
        else if (Step == 7)
        {
            if (!At(RevisitSlot::Crowd)) return false;
            BeforeBlock = Active->media.key.playbackGeneration;
            PC->SetPlayerInputBlocked(true);
            Step = 8;
        }
        else if (Step == 8)
        {
            if (Active || Count || UI->HasSegment()) return Fail(TEXT("Control loss did not cancel the channel"));
            PC->SetPlayerInputBlocked(false);
            Step = 9;
        }
        else if (Step == 9)
        {
            if (!At(RevisitSlot::Crowd)) return false;
            if (Active->media.key.playbackGeneration <= BeforeBlock) return Fail(TEXT("Crowd reused its old job"));
            Step = 10;
        }
        else if (Step == 10)
        {
            if (Count != 1) return false;
            const auto Progress = Host->View();
            if (!Progress || !Progress->crowdContentDelivered || Progress->teacherRecallDelivered || Active ||
                !RevisitTest::Face(*PC,*Root,*Scene,RevisitSlot::Teacher,2.3,true))
                return Fail(TEXT("First completed key did not leave Revisit open"));
            Step = 11;
        }
        else if (Step == 11 && Count==2)
        {
            Story->AdvanceNarrative();
            const auto End = Host->View();
            Test.TestTrue(TEXT("Both genuine receipts ended the run before scheduling more dialogue"),
                bStopped && End && End->phase==ExperimentPhase::Ended && End->teacherRecallDelivered &&
                End->crowdContentDelivered && !Story->CurrentSegment() && !UI->HasSegment() && Count==2);
            return true;
        }
        return false;
    }

private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<UExperimentSubsystem> Host;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    uint64 Run{}, Generation{}, Sequence{7000}, Token{}, FirstGeneration{}, BeforeBlock{}, LastSealed{};
    double Deadline = FPlatformTime::Seconds()+85.;
    int32 Step{}, Count{};
    bool bStopped{};

    FactContext Context() { return {Run,++Sequence,*Host->SampleBranchClock(),Generation}; }

    bool StartControlledRescue()
    {
        auto* D = Director.Get();
        if (!Host->SubmitWorldReceipt(D,ThreatDiscoveredFact{Context()}).accepted ||
            !Host->SubmitWorldReceipt(D,ActionUsedFact{Context(),801,ActionKind::Sword}).accepted ||
            !Host->SubmitWorldReceipt(D,AttackDirectedAtGoblinFact{Context(),801}).accepted ||
            !Host->SubmitWorldReceipt(D,ActionUsedFact{Context(),802,ActionKind::Magic}).accepted) return false;
        const auto Effects = Host->SubmitWorldReceipt(D,StableEncounterReceipt{
            {Context(),901,true},{Run,901,true,true,true,true,Generation}});
        if (!Effects.accepted || Effects.decision!=RescueDecision::Succeeded || Effects.commands.size()!=2) return false;
        for (const auto& Effect : Effects.commands)
        {
            if (!Host->ConsumeWorldEffect(D,Effect)) return false;
            if (Effect.kind==EffectKind::BeginTimeSkip) Token=Effect.requestId;
        }
        return Token != 0;
    }

    bool Ready(SkipMilestone Milestone)
    {
        const auto Effects = Host->SubmitWorldReceipt(Director.Get(),SkipReadyReceipt{Context(),Token,Milestone});
        return Effects.accepted && Effects.commands.empty();
    }

    void Deliver(const media::MediaJob& Job,ExperimentMoment Moment)
    {
        auto* D = Director.Get();
        const auto Expected = Count ? RevisitContentId::TeacherMixed : RevisitContentId::CrowdMixed;
        if (!Test.TestTrue(TEXT("Only freshly sealed, classified text jobs reach Session"),
            !D->GetNarrative()->CurrentSegment() && !D->GetPresentation()->HasSegment() &&
            Job.mode == media::DeliveryMode::TextFallback && Job.keyContent == Expected &&
            Job.key.runId == Run && Job.key.recoveryGeneration == Generation && Job.key.playbackGeneration > LastSealed))
            return;
        const auto Effects = Host->SubmitWorldReceipt(D,DeliveredContentReceipt{
            {Run,++Sequence,Moment,Generation},*Job.keyContent,Job.key.playbackGeneration});
        if (!Test.TestTrue(TEXT("Session accepted original paint instant"),Effects.accepted)) return;
        LastSealed = Job.key.playbackGeneration;
        ++Count;
        if (Count == 2)
            bStopped = Effects.commands.size()==1 && Effects.commands.front().kind==EffectKind::StopRun &&
                Host->ConsumeWorldEffect(D,Effects.commands.front());
        else Test.TestTrue(TEXT("Crowd alone cannot stop the run"),Effects.commands.empty());
    }

    bool Fail(const TCHAR* Reason)
    {
        Test.AddError(FString::Printf(TEXT("B10 NarrativeDelivery stage=%d count=%d: %s"),Step,Count,Reason));
        return true;
    }
};
}

bool FRevisitNarrativeChecks::RunTest(const FString&)
{
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (!World || Context.WorldType != EWorldType::Game) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World); It; ++It)
        {
            RevisitTest::RestoreLocalWindow(*World);
            ADD_LATENT_AUTOMATION_COMMAND(FPlayRevisit(*this,**It));
            return true;
        }
    }
    AddError(TEXT("Missing game world or Director"));
    return false;
}
#endif
