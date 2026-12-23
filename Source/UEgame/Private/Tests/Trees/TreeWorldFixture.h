#pragma once
#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeMotionComponent.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "World/Trees/TreeDataMapper.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

struct FTreeWorldFixture final : experiment::material::EnvironmentParticipant
{
    using FKey=experiment::material::TransactionKey;
    using FTransfer=experiment::material::MaterialTransfer;
    UWorld* World{};
    AActor* Host{};
    UTreeGeometryConfig* Config{};
    UTreeWorldComponent* Trees{};
    FVector Origin{240000,-240000,70000};
    FVector Center=Origin-FVector(0,0,500000);
    FWeaponCutProgress Weapon;
    FCombatEnvironmentSpan Input;
    TArray<FTreeBurnVolume> BeforeCuts;
    std::optional<FKey> Prepared;
    uint64 Next=1000,Revision=1,Aborted=0,PreparedRegions=0;
    double Now{};
    bool bReject{};
    ~FTreeWorldFixture()
    {
        if (Trees) Trees->ClearForest();
        if (Host) Host->Destroy();
    }

    bool Open(bool bPair=false)
    {
        for (const auto& Context:GEngine->GetWorldContexts())
            if (Context.WorldType==EWorldType::Game) World=Context.World();
        if (!World) return false;
        Host=World->SpawnActor<AActor>();
        if (!Host) return false;
        auto* Anchor=NewObject<USceneComponent>(Host);
        Host->SetRootComponent(Anchor);
        Anchor->RegisterComponent();
        Config=NewObject<UTreeGeometryConfig>(Host);
        Trees=NewObject<UTreeWorldComponent>(Host);
        Trees->RegisterComponent();
        TArray<FTransform> Poses{FTransform(Origin)};
        if (bPair) Poses.Add(FTransform(Origin+FVector(0,95,0)));
        Weapon.Action={{17,22,1},1};
        Weapon.LimitCm=Config->CutLimitCm;
        Input.Run=17;
        Input.Step=1;
        Input.Group=1;
        Input.Seconds=.05;
        Input.LockedForward=FVector::ForwardVector;
        return Trees->ResetForest(17,0,Center,500000,*Config,Poses,[this](){return Next++;},nullptr) &&
            Trees->BindDriver(1,1);
    }

    ATreeMaterialActor* Find(uint64 Entity=1000) const
    {
        return Cast<ATreeMaterialActor>(Trees->FindMaterialActor(Entity));
    }

    FWorldAudioFrame ReadAudio(FWorldAudioBinding Binding={17,1,0}) const
    {
        FWorldAudioFrame Out;
        Out.World=Binding;
        Trees->AppendAudioFrame(Out);
        return Out;
    }
    void Blade(double From,double To)
    {
        Input.Cut=&Weapon;
        Input.SwordStart={Origin+FVector(From-4,-60,100),Origin+FVector(From-4,160,100),4};
        Input.SwordEnd={Origin+FVector(To-4,-60,100),Origin+FVector(To-4,160,100),4};
    }

    TOptional<double> Prepare(double Burn=1)
    {
        FTreeMotionSpan Motion;
        if (!Trees->PrepareMotionSpan(Input.Seconds,Input.Bodies,Motion)) return {};
        FTreeEnvironmentRequest Request;
        Request.Prefix={17,Input.Recovery,1,1,Input.Step,Input.Group,1,Now,Now+Input.Seconds};
        Request.Revision=Revision;
        Request.BurnVolumes=&BeforeCuts;
        if (Burn!=1) Request.Burn.Add({Motion.Trees[0].Key,Burn});
        return Trees->PrepareCutStep(Input,Motion,Request,*this);
    }
    bool Commit()
    {
        if (!Trees->CommitPreparedStep(Input)) return false;
        Now+=Input.Seconds;
        ++Input.Group;
        return true;
    }
    bool Advance(double Burn=1)
    {
        const auto Accepted=Prepare(Burn);
        return Accepted && *Accepted==Input.Seconds && Commit();
    }
    bool Fell()
    {
        for (const auto End:{-12.,4.,20.})
        {
            Blade(-36,End);
            if (!Advance()) return false;
            Weapon.Entries.clear();
            ++Weapon.Action.serial;
        }
        Input.Cut=nullptr;
        return Find(1000) && Find(1001);
    }
    bool Ray(double Z,double& Depth) const
    {
        FHitResult Hit;
        const auto A=Origin+FVector(-60,0,Z), B=Origin+FVector(60,0,Z);
        if (!World->LineTraceSingleByChannel(Hit,A,B,ECC_Visibility) || Hit.GetActor()!=Find()) return false;
        Depth=Hit.ImpactPoint.X-Origin.X;
        return true;
    }
    bool PrepareMaterialTransfer(const FTransfer& T) override
    {
        if (Prepared || T.expectedEnvironmentRevision!=Revision) return false;
        for (const auto& Mapping:T.retained)
            if (!Mapping.sourceRegion || !Mapping.targetRegion || Mapping.vertices.size()<4 ||
                Mapping.triangles.size()<4 || !Mapping.materialLineage) return false;
        Prepared=T.key;
        PreparedRegions=T.retained.size();
        return true;
    }
    bool ValidatePreparedPatch(const FTransfer& T) const noexcept override
    {
        return !bReject && Prepared==T.key && T.expectedEnvironmentRevision==Revision;
    }
    void PublishPreparedPatchNoFail(const FKey& Key) noexcept override
    {
        if (Prepared==Key) { Prepared.reset(); ++Revision; }
    }
    void AbortPreparedPatch(const FKey& Key) noexcept override
    {
        if (Prepared==Key) { Prepared.reset(); ++Aborted; }
    }
};
