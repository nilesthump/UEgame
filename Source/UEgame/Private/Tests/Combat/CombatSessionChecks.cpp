#if WITH_DEV_AUTOMATION_TESTS
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalWorldRoot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatSessionCheck,"UEgame.B06.World.SessionBinding",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
class FDriveCombatSession final : public IAutomationLatentCommand
{
public:
    FDriveCombatSession(FAutomationTestBase& InTest,AExperimentPlayerController& PC,
        AExperimentWorldDirector& InDirector,UExperimentSubsystem& InHost)
        : Test(InTest),Controller(&PC),Director(&InDirector),Host(&InHost),Deadline(FPlatformTime::Seconds()+20.) {}

    ~FDriveCombatSession()
    {
        if (Controller.IsValid())
        {
            Controller->InterruptPlayerInput(EPlayerInterruption::Focus);
            for (const auto Key:Held.Array()) Send(Key,false);
        }
        if (bBound && Director.IsValid() && IsValid(Director->GetCombatWorld())) Director->GetCombatWorld()->StopRun();
        for (auto& Actor:Actors) if (Actor.IsValid()) Actor->Destroy();
    }

    bool Update() override
    {
        if (!Controller.IsValid() || !Director.IsValid() || !Host.IsValid() || FPlatformTime::Seconds()>Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Combat input lost the game binding or timed out at stage %d, projectile reservations %d"),
                Stage,Reserved));
            return true;
        }
        if (GFrameCounter<NextFrame) return false;
        auto* PC=Controller.Get();
        auto* Player=Cast<AExperimentCharacter>(PC->GetPawn());
        const auto View=Host->View();
        if (!Stage)
        {
            if (!View || View->phase!=experiment::ExperimentPhase::Rescue || !Player ||
                !PC->HasGameplayControl() || !Player->PlayerMovement()->IsMotionGrounded()) return false;
            const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
            if (!Camera || !Camera->GetFinalAim()) return false;
            auto* Viewport=PC->GetWorld()->GetGameViewport();
            if (!Test.TestTrue(TEXT("The normal game viewport routes this simulated input device to the possessed player"),
                Viewport && Viewport->Viewport && GEngine->GetLocalPlayerFromInputDevice(
                    Viewport,Device)==PC->GetLocalPlayer())) return true;
            Binding=Player->PlayerMovement()->GetMotionKey();
            if (!Test.TestTrue(TEXT("The normal player starts in an undiscovered rescue with the current final camera"),
                Binding.Run==View->runId && Binding.RecoveryGeneration==View->recoveryGeneration &&
                Camera->GetFinalAim()->Binding==Binding && !View->threatDiscoveredAt &&
                !View->swordUsed && !View->magicUsed && !View->firstAttackAt)) return true;
            if (!Test.TestTrue(TEXT("Director bound the real player, a child, five threats and the normal Session"),
                Bind(*Player,*Camera->GetFinalAim()))) return true;
            if (!Test.TestTrue(TEXT("Only a live run and generation can report discovery"),
                !Host->DiscoverThreat(Director.Get(),Binding.Run+1,Binding.RecoveryGeneration) &&
                !Host->DiscoverThreat(Director.Get(),Binding.Run,Binding.RecoveryGeneration+1) &&
                Host->DiscoverThreat(Director.Get(),Binding.Run,Binding.RecoveryGeneration))) return true;
            Send(EKeys::One,true);
            return Next();
        }
        if (!View || !Player || Binding!=Player->PlayerMovement()->GetMotionKey() ||
            View->phase!=experiment::ExperimentPhase::Rescue || !View->threatDiscoveredAt ||
            !Director->GetCombatWorld()->IsCombatReady() ||
            Vitals.ContainsByPredicate([](const auto& V){return !V.IsValid();}))
        {
            Test.AddError(FString::Printf(TEXT("The stable rescue binding was lost at input stage %d"),Stage));
            return true;
        }
        const bool bUnused=!View->swordUsed && !View->magicUsed && !View->firstAttackAt && Reserved==0;
        switch (Stage)
        {
        case 1:
            if (!Test.TestTrue(TEXT("Holding 1 aims without recording a method or first attack"),
                PC->IsAiming(EPlayerAttack::Fireball) && bUnused)) return true;
            Send(EKeys::M,true);
            break;
        case 2:
            if (!Test.TestTrue(TEXT("Entering the map cancels the pending cast without firing"),
                PC->IsMapInspecting() && !PC->IsAiming(EPlayerAttack::Fireball) && bUnused)) return true;
            Send(EKeys::M,false);
            Send(EKeys::One,false);
            break;
        case 3:
            if (!Test.TestTrue(TEXT("Release of a cancelled gesture publishes no usage"),bUnused)) return true;
            Send(EKeys::M,true);
            break;
        case 4:
        {
            Send(EKeys::M,false);
            if (!Test.TestTrue(TEXT("Gameplay recovered with both method flags clear"),
                PC->HasGameplayControl() && bUnused)) return true;
            const auto Now=Host->SampleBranchClock();
            if (!Test.TestTrue(TEXT("Rescue clock is available at the mapped mouse press"),Now.has_value())) return true;
            Pressed=*Now;
            Send(EKeys::LeftMouseButton,true);
            const auto Pending=Host->View();
            if (!Test.TestTrue(TEXT("The raw button edge alone does not publish the sword execution"),
                Pending && !Pending->swordUsed && !Pending->firstAttackAt)) return true;
            break;
        }
        case 5:
            Send(EKeys::LeftMouseButton,false);
            if (!Test.TestTrue(TEXT("A real directed sword miss records only sword use and starts the first attack clock"),
                View->swordUsed && !View->magicUsed && View->firstAttackAt && !Reserved && Vitals[1]->IsAlive() &&
                View->firstAttackAt->engineWorldSeconds>=Pressed.engineWorldSeconds &&
                View->firstAttackAt->realSeconds>=Pressed.realSeconds)) return true;
            First=*View->firstAttackAt;
            Send(EKeys::One,true);
            break;
        case 6:
            if (!Test.TestTrue(TEXT("A fresh fireball hold remains an aim until the last release"),
                PC->IsAiming(EPlayerAttack::Fireball) && View->swordUsed && !View->magicUsed &&
                SameFirst(*View) && !Reserved)) return true;
            Send(EKeys::One,false);
            break;
        case 7:
            if (!Test.TestTrue(TEXT("The final mapped release creates one projectile and adds only the missing method"),
                !PC->IsAiming(EPlayerAttack::Fireball) && Reserved==1 && View->swordUsed && View->magicUsed &&
                SameFirst(*View))) return true;
            break;
        case 8:
        {
            if (Vitals[1]->IsAlive()) return false;
            int32 SurvivingThreats=0;
            for (int32 I=1;I<Vitals.Num();++I) if (Vitals[I]->IsAlive()) ++SurvivingThreats;
            if (!Test.TestTrue(TEXT("One physical impact leaves the child, player and four threats active in rescue"),
                Reserved==1 && SurvivingThreats==4 && Vitals[0]->IsAlive() && Player->GetCombatStatus().bAlive &&
                View->swordUsed && View->magicUsed && SameFirst(*View) && !View->revisitStartedAt)) return true;
            FCombatBatch Replay;
            // Keep the first two probes newer than the live sequence so a
            // stale batch check cannot conceal a missing identity check.
            Replay.Encounter={Binding.Run+1,1000000,true,true,true,false,Binding.RecoveryGeneration};
            Test.TestFalse(TEXT("A different run cannot close the current combat batch"),
                Host->CommitCombatBatch(Director.Get(),Replay));
            Replay.Encounter.runId=Binding.Run;
            Replay.Encounter.recoveryGeneration=Binding.RecoveryGeneration+1;
            Test.TestFalse(TEXT("A different recovery generation cannot close the current combat batch"),
                Host->CommitCombatBatch(Director.Get(),Replay));
            Replay.Encounter.recoveryGeneration=Binding.RecoveryGeneration;
            Replay.Encounter.batchId=1;
            Test.TestFalse(TEXT("The first completed combat batch cannot be replayed"),
                Host->CommitCombatBatch(Director.Get(),Replay));
            const auto After=Host->View();
            Test.TestTrue(TEXT("Rejected replays leave the established rescue facts unchanged"),
                After && After->phase==experiment::ExperimentPhase::Rescue && SameFirst(*After) &&
                After->magicUsed && After->swordUsed && !After->revisitStartedAt);
            return true;
        }
        }
        return Next();
    }
private:
    bool Bind(AExperimentCharacter& Player,const FPlayerAimFrame& Aim)
    {
        auto* Root=Director->GetSpatialRoot();
        const auto* Frame=Root ? Root->GetResolvedFrameForRun(Binding.Run,Binding.RecoveryGeneration,
            Binding.SpatialRevision) : nullptr;
        auto* Config=LoadObject<UExperimentCombatConfig>(nullptr,TEXT("/Game/UEgame/Combat/DA_Combat.DA_Combat"));
        if (!Frame || !Config || !Config->ValidateValues()) return false;
        const auto Position=Player.GetActorLocation();
        const auto Up=Player.GetActorUpVector();
        const auto Facing=FVector::VectorPlaneProject(Aim.Direction,Up).GetSafeNormal();
        if (Facing.IsNearlyZero()) return false;
        const auto Right=FVector::CrossProduct(Up,Facing);
        const auto Center=FCombatDataMapper::Centimeters(Frame->centerMeters);
        const auto Muzzle=Position+Up*Config->MuzzleHeightCm+Aim.Direction*Config->MuzzleForwardCm;
        // Position the distant target under the real spherical trajectory, with
        // enough separation for the sword to miss and the explosion to be local.
        const auto OnRay=experiment::LatitudeTrajectory::SampleAtDistance({*Frame,FCombatDataMapper::Meters(Muzzle),
            FCombatDataMapper::Direction(Aim.Direction),Config->ProjectileRangeMeters},5.);
        if (!OnRay) return false;
        const FVector Positions[]{Position+Facing*460+Right*680,FCombatDataMapper::Centimeters(OnRay->positionMeters),
            Position+Facing*860+Right*340,Position+Facing*860-Right*340,
            Position+Facing*1150+Right*590,Position+Facing*1150-Right*590};
        FCombatWorldBindings In;
        In.SwordEntity=20;
        In.ReserveProjectile=[this](){return uint64(100+(++Reserved));};
        for (int32 I=0;I<UE_ARRAY_COUNT(Positions);++I)
        {
            const FVector Radial=(Positions[I]-Center).GetSafeNormal();
            const FVector Surface=Center+Radial*(Frame->radiusMeters*100.);
            FHitResult Floor;
            if (!Player.GetWorld()->LineTraceSingleByObjectType(Floor,Surface+Radial*200,Surface-Radial*200,
                FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(SessionCombatFloor),true)) ||
                Floor.GetComponent()!=Root->GetSurface()) return false;
            const FVector Place=Floor.ImpactPoint+Radial*100;
            auto* Actor=Player.GetWorld()->SpawnActor<ACharacter>(Place,FRotationMatrix::MakeFromXZ(-Facing,Radial).Rotator());
            if (!Actor) return false;
            Actors.Add(Actor);
            auto* Life=NewObject<UExperimentCombatantComponent>(Actor);
            Life->RegisterComponent();
            const FSphericalMotionKey Key{Binding.Run,uint64(I+2),1,Binding.SpatialRevision,Binding.RecoveryGeneration};
            const auto Role=I==0 ? experiment::CombatRole::Child : experiment::CombatRole::Goblin;
            if (!Life->ResetForRun(Key,Role,*Config)) return false;
            Vitals.Add(Life);
            In.Participants.Add({Key,Actor,I==0 ? uint64(0) : uint64(I+20)});
        }
        bBound=Director->BindRescueCombat(MoveTemp(In));
        return bBound && Director->GetCombatWorld()->IsCombatReady();
    }

    bool SameFirst(const experiment::ExperimentViewProjection& View) const
    {
        return View.firstAttackAt && View.firstAttackAt->engineWorldSeconds==First.engineWorldSeconds &&
            View.firstAttackAt->realSeconds==First.realSeconds;
    }

    bool Next()
    {
        ++Stage;
        NextFrame=GFrameCounter+4;
        return false;
    }

    void Send(FKey Key,bool bPress)
    {
        auto* V=Controller->GetWorld()->GetGameViewport();
        if (!V || !V->Viewport) return;
        if (bPress) Held.Add(Key); else Held.Remove(Key);
        V->InputKey(FInputKeyEventArgs::CreateSimulated(Key,bPress ? IE_Pressed : IE_Released,
            bPress ? 1.f : 0.f,0,Device,false,V->Viewport));
    }

    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentPlayerController> Controller;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<UExperimentSubsystem> Host;
    TArray<TWeakObjectPtr<ACharacter>> Actors;
    TArray<TWeakObjectPtr<UExperimentCombatantComponent>> Vitals;
    FInputDeviceId Device=FInputDeviceId::CreateFromInternalId(0);
    TSet<FKey> Held;
    FSphericalMotionKey Binding;
    experiment::ExperimentMoment Pressed{},First{};
    double Deadline{};
    uint64 NextFrame{};
    int32 Stage{},Reserved{};
    bool bBound{};
};
}

bool FCombatSessionCheck::RunTest(const FString&)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (Context.WorldType!=EWorldType::Game || !World || !World->GetGameInstance()) continue;
        auto* Host=World->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* PC=Cast<AExperimentPlayerController>(World->GetFirstPlayerController());
        TActorIterator<AExperimentWorldDirector> Directors(World);
        if (Host && PC && Directors)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FDriveCombatSession(*this,*PC,**Directors,*Host));
            return true;
        }
    }
    AddError(TEXT("A normal running game with the bound player, Director and Session is required"));
    return false;
}
#endif
