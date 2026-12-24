#pragma once
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentWeapon.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"

class FAutomationTestBase;

struct FCombatWorldFixture
{
    UWorld* World{};
    ASphericalWorldRoot* Root{};
    AExperimentCharacter* Hero{};
    UExperimentCombatConfig* Data{};
    UExperimentCombatWorldComponent* Driver{};
    TArray<ACharacter*> Characters;
    TArray<UExperimentCombatantComponent*> Vital;
    TArray<FSphericalMotionKey> Keys;
    TArray<FCombatBatch> Batches;
    TFunction<bool(const FCombatBatch&)> AcceptBatch;
    FVector Origin{};
    double Now=5;
    uint64 NextEntity=100,Order{};
    bool CheckConsumedLanding(FAutomationTestBase& Test);
    ~FCombatWorldFixture()
    {
        if (Driver) Driver->StopRun();
        for (auto* Character:Characters) if (IsValid(Character)) Character->Destroy();
        if (Root) Root->Destroy();
    }
    bool Open(FVector First,FVector Child,FVector Next=FVector(1200,650,0),FCombatEncounterPort Encounter={},
        FCombatEnvironmentPort Environment={},TOptional<double> CapLatitudeDegrees={})
    {
        for (const auto& Context:GEngine->GetWorldContexts())
            if (Context.WorldType==EWorldType::Game) World=Context.World();
        const auto* SpatialPath=TEXT("/Game/UEgame/World/Spherical/DA_SphericalWorld.DA_SphericalWorld");
        const auto* PlayerPath=TEXT("/Game/UEgame/Player/DA_ExperimentPlayer.DA_ExperimentPlayer");
        auto* Spatial=LoadObject<USphericalWorldConfig>(nullptr,SpatialPath);
        auto* Player=LoadObject<UExperimentPlayerConfig>(nullptr,PlayerPath);
        if (!World || !Spatial || !Player) return false;
        Root=World->SpawnActor<ASphericalWorldRoot>(FVector(-190000,160000,80000),FRotator::ZeroRotator);
        if (!Root) return false;
        if (CapLatitudeDegrees)
        {
            // Rotate only the geographic basis. Keep the authored mesh, walls and scale.
            Spatial=DuplicateObject<USphericalWorldConfig>(Spatial,Root);
            if (!Spatial) return false;
            const double Angle=FMath::DegreesToRadians(*CapLatitudeDegrees);
            Spatial->NorthAxisLocal=Spatial->NorthLocal*FMath::Cos(Angle)+Spatial->UpLocal*FMath::Sin(Angle);
            Spatial->PrimeMeridianLocal=Spatial->UpLocal*FMath::Cos(Angle)-Spatial->NorthLocal*FMath::Sin(Angle);
        }
        if (!Root->InitializeSpatial(Spatial)) return false;
        Root->BindCheckpointRun(81,0);
        const auto* Frame=Root->GetResolvedFrame();
        if (!Frame) return false;
        Origin=FCombatDataMapper::Centimeters(Frame->centerMeters)+
            FCombatDataMapper::ToVector(Frame->up)*(Frame->radiusMeters*100.+110.);
        Data=NewObject<UExperimentCombatConfig>(Root);
        Data->ClubSeconds=Data->SwordSeconds;
        Data->ClubWindupSeconds=.01;
        FCombatWorldBindings Bind;
        Bind.Encounter=MoveTemp(Encounter);
        Bind.SwordEntity=20;
        Bind.Clock=[this]{return std::optional{experiment::ExperimentMoment{Now,Now}};};
        Bind.Gameplay=[](){return true;};
        Bind.CommitBatch=[this](const FCombatBatch& Batch)
        {
            if (AcceptBatch && !AcceptBatch(Batch)) return false;
            Batches.Add(Batch);
            return true;
        };
        Bind.ReserveProjectile=[this](){return ++NextEntity;};
        Bind.Environment.CutLimitCm=5.;
        Bind.Environment.PreparePrefix=[](const FCombatEnvironmentSpan& Span){return TOptional<double>(Span.Seconds);};
        Bind.Environment.CommitPrefix=[](const FCombatEnvironmentSpan& Span){
            auto* Cut=Span.Cut;
            if (!Cut || !Cut->Entries.empty()) return true;
            using namespace experiment::material;
            const auto& A=Cut->Action;
            const ContactPrefix Prefix{Span.Run,Span.Recovery,1,1,Span.Step,Span.Group,1,1.,1.+Span.Seconds};
            const CutBudgetDelta Delta{A.source.entity,A.source.generation,A.serial,Cut->Revision,21,7,3.};
            const MaterialTransfer Transfer{{Prefix,1},1,{},std::span<const CutBudgetDelta>(&Delta,1),{}};
            if (!Cut->ValidateCutBudget(Transfer)) return false;
            Cut->PublishCutBudgetNoFail(Transfer);
            return true;
        };
        Bind.Environment.AbortPrefix=[]{};
        if (Environment.PreparePrefix) Bind.Environment=MoveTemp(Environment);
        const FVector Positions[]{FVector::ZeroVector,Child,First,Next,{1400,850,0},{1550,1000,0},{1700,1150,0}};
        for (int32 I=0;I<7;++I)
        {
            const FSphericalMotionKey K{81,uint64(I+1),1,Root->GetSpatialRevision(),0};
            const auto Place=Origin+Positions[I];
            ACharacter* Actor;
            if (!I)
            {
                Hero=World->SpawnActor<AExperimentCharacter>(Place,FRotator::ZeroRotator);
                Actor=Hero;
                Bind.PlayerKey=K;
            }
            else Actor=World->SpawnActor<ACharacter>(Place,FRotator::ZeroRotator);
            if (!Actor) return false;
            Characters.Add(Actor);
            Keys.Add(K);
            if (I==0)
            {
                if (!Hero->ResetForRun(K,*Root,*Player,[]{return true;},[this]{return Now;})) return false;
            }
            else Bind.Participants.Add({K,Actor,I==1 ? uint64(0) : uint64(I+20)});
            auto* Life=Actor->FindComponentByClass<UExperimentCombatantComponent>();
            if (!Life)
            {
                Life=NewObject<UExperimentCombatantComponent>(Actor);
                Life->RegisterComponent();
            }
            using Role=experiment::CombatRole;
            if (!Life->ResetForRun(K,I==0 ? Role::Player : (I==1 ? Role::Child : Role::Goblin),*Data)) return false;
            Vital.Add(Life);
        }
        Driver=NewObject<UExperimentCombatWorldComponent>(Root);
        Driver->RegisterComponent();
        return Driver->BindRun(*Hero,*Root,*Data,MoveTemp(Bind));
    }
    bool Step(float Seconds)
    {
        Now+=Seconds;
        const auto Count=Batches.Num();
        Driver->TickComponent(Seconds,LEVELTICK_All,&Driver->PrimaryComponentTick);
        return Driver->IsCombatReady() && Batches.Num()==Count+1;
    }
    bool Queue(EPlayerAttack Move,FVector Aim=FVector::ForwardVector)
    {
        ++Order;
        const FPlayerAimFrame View{Keys[0],1,Order,GFrameCounter,Now,Origin-FVector(200,0,-80),Aim,false};
        return Hero->ConsumeAttack.Execute({Move,{81,0,1,Order},Order,1,View});
    }
};
