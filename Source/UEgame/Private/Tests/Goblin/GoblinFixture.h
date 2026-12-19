#pragma once
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "NavigationSystem.h"
#include "UObject/StrongObjectPtr.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinAIController.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Navigation/SphericalNavigationConfig.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatConfig.h"

struct FGoblinFixture
{
    TStrongObjectPtr<UGameInstance> Instance;
    ASphericalWorldRoot* Root{};
    AExperimentCharacter* Hero{};
    UEncounterBehaviorComponent* Encounter{};
    UExperimentCombatWorldComponent* Combat{};
    USphericalNavigationComponent* Navigation{};
    UGoblinConfig* Config{};
    UExperimentCombatConfig* Fight{};
    UWorld* World{};
    FVector Start{};
    uint64 Batch{},Executions{},Projectile=1000000,Input{};
    bool bPlay{};

    bool Open()
    {
        // A dedicated game context prevents this fixture's Recast backend
        // and actors from affecting the map owned by the real Director.
        Instance.Reset(NewObject<UGameInstance>(GEngine));
        Instance->InitializeStandalone();
        auto* Initial=Instance->GetWorld();
        UWorld::InitializationValues Init;
        Init.AllowAudioPlayback(false).CreatePhysicsScene(true).ShouldSimulatePhysics(true)
            .EnableTraceCollision(true).CreateNavigation(false).CreateAISystem(true)
            .SetDefaultGameMode(AGameModeBase::StaticClass());
        World=UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&Init);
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
        Root=World->SpawnActor<ASphericalWorldRoot>(FVector(155000,121000,98000),FRotator::ZeroRotator);
        if (!Root || !Spatial || !Root->InitializeSpatial(Spatial)) return false;
        Root->BindCheckpointRun(87,0);
        const auto* Frame=Root->GetResolvedFrame();
        if (!Frame) return false;
        Start=FSphericalDataMapper::Centimeters(Frame->centerMeters)+
            FSphericalDataMapper::ToVector(Frame->up)*(Frame->radiusMeters*100.+98.);
        Hero=World->SpawnActor<AExperimentCharacter>(Start,FRotator::ZeroRotator);
        Encounter=NewObject<UEncounterBehaviorComponent>(Root);
        Combat=NewObject<UExperimentCombatWorldComponent>(Root);
        Encounter->RegisterComponent();
        Combat->RegisterComponent();
        Config=NewObject<UGoblinConfig>(Root);
        Config->RingMeters=4.;
        Config->FirstStrikeSeconds=2.;
        Config->InitialSpacingSeconds=0.;
        Config->AttackIntervalSeconds=1.75;
        Fight=NewObject<UExperimentCombatConfig>(Root);
        Fight->ClubWindupSeconds=.7;
        return Hero && Bind(0);
    }

    bool Bind(uint64 Generation,uint64 Run=87)
    {
        auto* NavData=LoadObject<USphericalNavigationConfig>(nullptr,TEXT("/Game/UEgame/World/Navigation/DA_SphericalNavigation.DA_SphericalNavigation"));
        auto* Player=LoadObject<UExperimentPlayerConfig>(nullptr,TEXT("/Game/UEgame/Player/DA_ExperimentPlayer.DA_ExperimentPlayer"));
        if (!Player || !NavData) return false;
        if (!Navigation)
        {
            Navigation=NewObject<USphericalNavigationComponent>(Root);
            Navigation->RegisterComponent();
        }
        if (Navigation->GetBinding().Run!=Run && !Navigation->PrepareNavigation(Run,Generation,*Root,*NavData)) return false;
        if (Navigation->GetBinding().WorldGeneration!=Generation) return false;
        const FSphericalMotionKey Key{Run,1,Generation+1,Root->GetSpatialRevision(),Generation};
        const auto Gameplay=[this](){return bPlay;};
        auto* Vital=Hero->FindComponentByClass<UExperimentCombatantComponent>();
        if (!Hero->ResetForRun(Key,*Root,*Player,Gameplay,[this](){return double(World->GetTimeSeconds());}) ||
            !Vital || !Vital->ResetForRun(Key,experiment::CombatRole::Player,*Fight)) return false;
        FCombatWorldBindings In;
        In.PlayerKey=Key;
        In.SwordEntity=20;
        In.Gameplay=Gameplay;
        In.Clock=[this]()->std::optional<experiment::ExperimentMoment>
        {
            const double Time=World->GetTimeSeconds();
            return experiment::ExperimentMoment{Time,Time};
        };
        In.ReserveProjectile=[this](){return ++Projectile;};
        In.CommitBatch=[this](const FCombatBatch& Value)
        {
            Batch=Value.Encounter.batchId;
            Executions+=Value.Executions.Num();
            return true;
        };
        In.Environment.CutLimitCm=5;
        if (!Encounter->BindRun(*Hero,*Root,*Navigation,*Config,*Fight,In)) return false;
        Encounter->BindClock(In.Gameplay,In.Clock);
        return Combat->BindRun(*Hero,*Root,*Fight,MoveTemp(In)) && Encounter->ConnectCombat(*Combat);
    }

    bool DirectAt(ACharacter& Target)
    {
        const auto K=Hero->PlayerMovement()->GetMotionKey();
        const FVector Aim=(Target.GetActorLocation()-Hero->GetActorLocation()).GetSafeNormal();
        ++Input;
        const FPlayerAimFrame View{K,1,Input,GFrameCounter,double(World->GetTimeSeconds()),Start,Aim,false};
        if (!Hero->ConsumeAttack.Execute({EPlayerAttack::Horizontal,{K.Run,K.RecoveryGeneration,1,Input},Input,1,View}))
            return false;
        Combat->TickComponent(.001f,LEVELTICK_All,&Combat->PrimaryComponentTick);
        return Combat->IsCombatReady() && Executions==Input;
    }

    ~FGoblinFixture()
    {
        if (!Instance.IsValid()) return;
        UWorld* Owned=Instance->GetWorld();
        if (Owned && Owned->GetBegunPlay())
        {
            if (IsValid(Combat)) Combat->StopRun();
            if (IsValid(Encounter)) Encounter->StopRun();
            if (IsValid(Navigation)) Navigation->CancelAndDrain();
            Owned->BeginTearingDown();
            Owned->EndPlay(EEndPlayReason::Quit);
        }
        Instance->Shutdown();
        if (Owned) { GEngine->DestroyWorldContext(Owned); Owned->DestroyWorld(false); }
    }
};
