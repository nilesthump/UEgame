#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "Misc/AutomationTest.h"
#include "NavigationSystem.h"
#include "UObject/StrongObjectPtr.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentTransitionComponent.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Navigation/SphericalNavigationConfig.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "World/Trees/TreeWorldComponent.h"

namespace {
class FEnvironmentNavJob final : public IAutomationLatentCommand
{
public:
    explicit FEnvironmentNavJob(FAutomationTestBase& InTest) : Test(InTest) {}
    ~FEnvironmentNavJob()
    {
        if (!Instance.IsValid()) return;
        auto* World=Instance->GetWorld();
        if (World && World->GetBegunPlay())
        {
            World->BeginTearingDown();
            World->EndPlay(EEndPlayReason::Quit);
        }
        Instance->Shutdown();
        if (World) { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); }
    }

    bool Start()
    {
        Instance.Reset(NewObject<UGameInstance>(GEngine));
        Instance->InitializeStandalone();
        auto* Initial=Instance->GetWorld();
        UWorld::InitializationValues Init;
        Init.AllowAudioPlayback(false).CreatePhysicsScene(true).ShouldSimulatePhysics(true)
            .EnableTraceCollision(true).CreateNavigation(false).CreateAISystem(true)
            .SetDefaultGameMode(AGameModeBase::StaticClass());
        auto* World=UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&Init);
        if (!World) return false;
        World->SetGameInstance(Instance.Get());
        Instance->GetWorldContext()->SetCurrentWorld(World);
        Initial->DestroyWorld(false);
        FURL URL;
        if (!World->SetGameMode(URL)) return false;
        World->InitializeActorsForPlay(URL);
        FNavigationSystem::AddNavigationSystemToWorld(*World,FNavigationSystemRunMode::GameMode);
        World->BeginPlay();
        auto* Spatial=LoadObject<USphericalWorldConfig>(nullptr,TEXT("/Game/UEgame/World/Spherical/DA_SphericalWorld.DA_SphericalWorld"));
        auto* NavConfig=LoadObject<USphericalNavigationConfig>(nullptr,TEXT("/Game/UEgame/World/Navigation/DA_SphericalNavigation.DA_SphericalNavigation"));
        auto* Root=World->SpawnActor<ASphericalWorldRoot>(FVector(210000,180000,150000),FRotator(42,15,0));
        if (!Spatial || !NavConfig || !Root || !Root->InitializeSpatial(Spatial)) return false;
        Root->BindCheckpointRun(17,0);
        Nav=NewObject<USphericalNavigationComponent>(Root);
        Trees=NewObject<UTreeWorldComponent>(Root);
        Environment=NewObject<UEnvironmentWorldComponent>(Root);
        Transition=NewObject<UEnvironmentTransitionComponent>(Root);
        for (UActorComponent* Component:TArray<UActorComponent*>{Nav.Get(),Trees.Get(),Environment.Get(),Transition.Get()})
        {
            Root->AddInstanceComponent(Component);
            Component->RegisterComponent();
        }
        if (!Nav->PrepareNavigation(17,0,*Root,*NavConfig)) return false;
        SpatialRoot=Root;
        Deadline=FPlatformTime::Seconds()+70.;
        return true;
    }

    bool PrepareForest()
    {
        auto* Root=SpatialRoot.Get();
        if (!Root || !Root->GetResolvedFrame()) return false;
        const auto Frame=*Root->GetResolvedFrame();
        const auto Center=FSphericalDataMapper::Centimeters(Frame.centerMeters);
        const experiment::NavChartDomain Chart{Frame,.9,-25,30};
        const auto At=[&](double X)
        {
            const FVector Point=FSphericalDataMapper::Centimeters(*experiment::NavChartMath::NavToWorld(Chart,{X,15,0}));
            return FTransform(FRotationMatrix::MakeFromZ((Point-Center).GetSafeNormal()).ToQuat(),Point);
        };
        auto* Config=NewObject<UEnvironmentConfig>(Root);
        Config->GrassBurnSeconds=.15;
        auto* Wood=NewObject<UTreeGeometryConfig>(Root);
        const TArray<FTransform> Poses{At(0)},Grass{At(3)};
        if (!Test.TestTrue(TEXT("Initial obstacle dirties an already published navigation source"),
            Trees->ResetForest(17,0,Center,Frame.radiusMeters*100.,*Wood,Poses,[]{return uint64(101);},Nav.Get()) &&
            Nav->GetPublishedRevision()==0)) return false;
        if (!Test.TestTrue(TEXT("Material bindings use the tilted root and live collision"),
            Environment->BeginEpoch(Trees.Get(),Config,{17,0,1,1},Center,Root->GetSpatialRevision(),Grass))) return false;
        FCombatEnvironmentPort Old;
        FCombatEnvironmentSpan Input;
        Input.Run=17;
        Input.Step=Input.Group=1;
        Input.Seconds=.01;
        Input.Ignitions.Add({{{17,1,1},9},10,Grass[0].GetLocation(),5});
        if (!Test.TestTrue(TEXT("A live impact and the old clock commit before sealing"),
            Environment->BindCombat(Old) && Old.PreparePrefix(Input) && Old.CommitPrefix(Input) &&
            Transition->BeginSettlement(*Environment.Get(),42,{17,0,1,2},{}) &&
            Transition->PumpSettlement(42,0) && Transition->GetStage()==EEnvironmentStage::PreparingLayout)) return false;
        if (!Test.TestTrue(TEXT("A pending build keeps the replacement epoch closed"),
            Transition->PrepareRevisit(42,{17,0,2,3},50,*Nav.Get()) && !Old.PreparePrefix(Input) &&
            !Transition->PollEnvironmentReady(42,0,*Nav.Get()))) return false;
        const auto& State=Environment->ReadEnvironment();
        Deadline=FPlatformTime::Seconds()+70.;
        return State.Clock.schedule==experiment::RainSchedule::None && State.Clock.seconds==0 &&
            State.Layout.Num()>=2 && State.Materials[1].remaining==0 && State.Materials.back().remaining>0 &&
            State.Materials.back().wetness==0 && Environment->BindCombat(Standby) && !Standby.PreparePrefix(Input);
    }

    bool Update() override
    {
        if (!Nav.IsValid() || !Environment.IsValid() || !Transition.IsValid() || FPlatformTime::Seconds()>Deadline)
        {
            Test.AddError(TEXT("Actual environment/navigation layout did not become ready in time"));
            return true;
        }
        if (!bPrepared)
        {
            if (!Nav->GetPublishedRevision()) return false;
            if (!Test.TestTrue(TEXT("Burnt grass and new shoots coexist without old lease access"),
                PrepareForest())) return true;
            bPrepared=true;
            return false;
        }
        const auto Receipt=Transition->PollEnvironmentReady(42,0,*Nav.Get());
        if (!Receipt) return false;
        auto Stale=*Receipt;
        ++Stale.NavRevision;
        Test.TestTrue(TEXT("Ready is scoped to live obstacle versions, current token and recovery"),
            Nav->MatchesObstacle(101,1,1,1) && Nav->GetPublishedRevision()==Receipt->NavRevision &&
            !Transition->PollEnvironmentReady(41,0,*Nav.Get()) && !Transition->PollEnvironmentReady(42,1,*Nav.Get()) &&
            !Transition->OpenRevisit(Stale,*Nav.Get()) && Transition->OpenRevisit(*Receipt,*Nav.Get()));
        FCombatEnvironmentSpan Input;
        Input.Run=17;
        Input.Step=Input.Group=1;
        Input.Seconds=.01;
        Test.TestTrue(TEXT("Opening consumes the matching receipt and keeps the old sealed history"),
            !Transition->OpenRevisit(*Receipt,*Nav.Get()) && Standby.PreparePrefix(Input) &&
            Standby.CommitPrefix(Input) && Environment->ReadEnvironment().Clock.seconds==.01 &&
            Environment->ReadOutcome() && Environment->ReadOutcome()->clock.seconds==300 &&
            !Environment->ReadOutcome()->history.empty());
        Transition->CancelJob();
        Nav->CancelAndDrain();
        Environment->ResetEnvironment();
        Trees->ClearForest();
        return true;
    }

private:
    FAutomationTestBase& Test;
    TStrongObjectPtr<UGameInstance> Instance;
    TWeakObjectPtr<ASphericalWorldRoot> SpatialRoot;
    bool bPrepared{};
    TWeakObjectPtr<USphericalNavigationComponent> Nav;
    TWeakObjectPtr<UTreeWorldComponent> Trees;
    TWeakObjectPtr<UEnvironmentWorldComponent> Environment;
    TWeakObjectPtr<UEnvironmentTransitionComponent> Transition;
    FCombatEnvironmentPort Standby;
    double Deadline{};
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnvironmentNavigationCheck,"UEgame.B09.World.RecastReadiness",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FEnvironmentNavigationCheck::RunTest(const FString&)
{
    auto Job=MakeShared<FEnvironmentNavJob>(*this);
    if (!TestTrue(TEXT("An isolated tilted game world starts its own navigation backend"),
        Job->Start())) return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(Job);
    return true;
}
#endif
