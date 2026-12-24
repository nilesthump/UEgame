#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Combat/RescueTransitionTrace.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Environment/EnvironmentTransitionComponent.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"
#include "Misc/AutomationTest.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalWorldRoot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatVictoryCheck,"UEgame.B06.World.RescueVictory",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
class FPlayMagicRescue final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    FRescueTransitionTrace TransitionTrace;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<ACharacter> Child;
    TArray<TWeakObjectPtr<ACharacter>> Enemies;
    FKey Rock;
    FVector WalkStart{};
    bool bObservedFlight{};
    double Deadline;
    double NextCast{};
    uint64 InputFrame{};
    int32 Step{},Attempts{},LastLiving{5};
    bool bWalking{},bCharging{},bCovered{},bRevealing{},bStopAtSkip{};

    void Input(FKey Key,bool bDown)
    {
        auto* V=Director.IsValid() ? Director->GetWorld()->GetGameViewport() : nullptr;
        if (!V || !V->Viewport) return;
        V->InputKey(FInputKeyEventArgs::CreateSimulated(Key,bDown ? IE_Pressed : IE_Released,bDown ? 1.f : 0.f,
            0,FInputDeviceId::CreateFromInternalId(0),false,V->Viewport));
    }

    void Release()
    {
        if (bWalking) Input(EKeys::W,false);
        if (bCharging) Input(Rock,false);
        bWalking=bCharging=false;
    }

    void AbortInput()
    {
        if (!bWalking && !bCharging) return;
        auto* World=Director.IsValid() ? Director->GetWorld() : nullptr;
        auto* PC=World ? Cast<AExperimentPlayerController>(World->GetFirstPlayerController()) : nullptr;
        if (!IsValid(PC)) return;
        // A normal rock release commits a cast. Cancel before sending cleanup edges.
        PC->InterruptPlayerInput(EPlayerInterruption::Focus);
        Release();
    }

    bool Fail(const FString& Why)
    {
        TransitionTrace.Report(Test);
        AbortInput();
        Test.AddError(FString::Printf(TEXT("RescueVictory stage=%d casts=%d threats=%d %s"),
            Step,Attempts,LastLiving,*Why));
        return true;
    }

    static bool Alive(const ACharacter* Character)
    {
        auto* Life=IsValid(Character) ? Character->FindComponentByClass<UExperimentCombatantComponent>() : nullptr;
        return Life && Life->IsAlive();
    }

    // Sample the existing rescue on the game thread without delaying the next input.
    bool FlightCheckFailed(const AExperimentCharacter& Hero,FSphericalMotionKey Key)
    {
        for (TActorIterator<AExperimentProjectile> It(Hero.GetWorld());It;++It)
        {
            const auto& Flight=It->ReadFlight();
            if (Flight.bEnded || Flight.Move!=experiment::CombatMove::Rock || Flight.Travelled<=0.) continue;
            const auto* Root=Director->GetSpatialRoot();
            const auto* Nav=Director->GetWorldNavigation();
            const auto* Frame=Root ? Root->GetResolvedFrameForRun(Key.Run,Key.RecoveryGeneration,Key.SpatialRevision) : nullptr;
            const experiment::CombatEntityKey Source{Key.Run,Key.Entity,Key.BindingRevision};
            if (!Frame || !Hero.IsBoundToRoot(Root) || !Nav || Flight.Action.source!=Source ||
                Flight.SpatialRevision!=Key.SpatialRevision || Flight.Launch.frame!=*Frame)
                return Fail(TEXT("Live rock and player do not share the active spherical frame"));
            const auto Binding=Nav->GetBinding();
            if (Binding.Run!=Key.Run || Binding.WorldGeneration!=Key.RecoveryGeneration ||
                Binding.SpatialRevision!=Key.SpatialRevision)
                return Fail(TEXT("Navigation belongs to a different run, recovery or spatial revision"));
            const auto Revision=Nav->GetPublishedRevision();
            if (!Revision) continue; // A landscape update may temporarily withdraw the route revision.
            // Convert independently of the production mapper used by both navigation and flight.
            const auto Cm=[](experiment::Vec3d V) { return FVector(V.x,V.y,V.z)*100.; };
            const FVector Center=Cm(Frame->centerMeters);
            const FVector Up=(Hero.GetActorLocation()-Center).GetSafeNormal();
            const double Moved=FVector::VectorPlaneProject(Hero.GetActorLocation()-WalkStart,Up).Size();
            if (Moved<=1. || !Nav->GetSphereCenterCm().Equals(Center,.1) ||
                !Hero.PlayerMovement()->GetGravityDirection().Equals(-Up,.003) || !Hero.GetActorUpVector().Equals(Up,.003))
                return Fail(TEXT("Expected real displacement, radial movement and the navigation center in centimeters"));
            const auto Point=experiment::LatitudeTrajectory::SampleAtDistance(Flight.Launch,Flight.Travelled);
            if (!Point || !It->GetActorLocation().Equals(Cm(Point->positionMeters),.1))
                return Fail(TEXT("Live rock pose differs from its meter trajectory converted to centimeters"));
            Test.AddInfo(FString::Printf(TEXT("Shared sphere frame=%llu run=%llu recovery=%llu spatial=%llu nav=%llu "
                "player moved %.1f cm, rock=%llu at %.3f m, pose error %.4f cm"),
                uint64(GFrameCounter),Key.Run,Key.RecoveryGeneration,Key.SpatialRevision,Revision,Moved,Flight.Entity,
                Flight.Travelled,FVector::Distance(It->GetActorLocation(),Cm(Point->positionMeters))));
            bObservedFlight=true;
            break;
        }
        return false;
    }

    // Only steer the view. A release still has to pass the viewport, Enhanced
    // Input, camera finalization, the physical muzzle and real impact sampling.
    void Aim(AExperimentPlayerController& PC,const ACharacter& Hero,const ACharacter& Target) const
    {
        using Map=FCombatDataMapper;
        const auto& Frame=*Director->GetSpatialRoot()->GetResolvedFrame();
        const auto Center=Map::Centimeters(Frame.centerMeters);
        const auto Origin=Hero.GetActorLocation()+Hero.GetActorUpVector()*32.;
        const auto Body=Target.GetActorLocation()-Center;
        const auto Lead=FMath::Min(.35,FVector::Distance(Target.GetActorLocation(),Origin)/2600.);
        const auto Goal=Center+(Body+Target.GetVelocity()*Lead).GetSafeNormal()*(Body.Size()+43.);
        auto Direction=(Goal-Origin).GetSafeNormal();
        for (int32 I=0;I<3;++I)
        {
            const FVector Muzzle=Origin+Direction*60.;
            const auto Range=FVector::Distance(Muzzle,Goal);
            const experiment::LatitudeLaunch CastPath{Frame,Map::Meters(Muzzle),Map::Direction(Direction),45.};
            const auto Point=experiment::LatitudeTrajectory::SampleAtDistance(CastPath,Range/100.);
            if (!Point || Range<70.) break;
            Direction=(Direction+(Goal-Map::Centimeters(Point->positionMeters))/Range).GetSafeNormal();
        }
        PC.SetControlRotation(Direction.Rotation());
    }

public:
    FPlayMagicRescue(FAutomationTestBase& In,AExperimentWorldDirector& World,bool bOnlyRescue=false)
        : Test(In),Director(&World),Deadline(FPlatformTime::Seconds()+100.),bStopAtSkip(bOnlyRescue) {}
    ~FPlayMagicRescue() { AbortInput(); }

    bool Update() override
    {
        using Phase=experiment::ExperimentPhase;
        if (!Director.IsValid()) return Fail(TEXT("Lost director"));
        auto* Host=Director->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* Recovery=Host ? Host->GetRecoveryCoordinator() : nullptr;
        auto* PC=Cast<AExperimentPlayerController>(Director->GetWorld()->GetFirstPlayerController());
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* AI=Director->GetEncounter();
        auto* Combat=Director->GetCombatWorld();
        auto* Environment=Director->GetEnvironment();
        auto* Era=Director->FindComponentByClass<UEnvironmentTransitionComponent>();
        if (!Recovery || !Hero || !AI || !Combat || !Environment || !Era || !Host->View())
            return Fail(TEXT("Missing normal world bindings"));
        const auto View=Host->View().GetValue();
        const auto& World=Environment->ReadEnvironment();
        const auto Key=Hero->PlayerMovement()->GetMotionKey();
        if (FPlatformTime::Seconds()>Deadline || View.phase==Phase::Ended ||
            Recovery->GetState()==EExperimentRecoveryState::RecoveryPaused || Era->GetStage()==EEnvironmentStage::Failed)
            return Fail(FString::Printf(TEXT("phase=%d recovery=%d epoch=%llu stage=%d mode=%d clock=%.2f "
                "player=%s ready=%d magic=%d child=%d %s"),int32(View.phase),int32(Recovery->GetState()),
                World.Lease.Epoch,int32(Era->GetStage()),int32(World.Mode),World.Clock.seconds,
                *Hero->GetActorLocation().ToCompactString(),Combat->IsCombatReady(),View.magicUsed,Alive(Child.Get()),
                *Recovery->GetLastDiagnostic()));
        if (Step==0)
        {
            if (!Hero->CanPlay() || !Hero->PlayerMovement()->IsMotionGrounded() || !PC->HasGameplayControl())
                return false;
            if (View.phase!=Phase::Rescue || View.threatDiscoveredAt || !AI->IsReady() || !Alive(AI->GetChild()) ||
                World.Lease.Epoch!=1 || World.Mode!=EEnvironmentMode::Live ||
                World.Clock.schedule!=experiment::RainSchedule::Rescue) return Fail(TEXT("Expected a fresh rescue"));
            Child=AI->GetChild();
            for (auto* A:AI->GetGoblins()) if (Alive(A)) Enemies.Add(A);
            const auto* Config=Hero->GetPlayerConfig();
            for (const auto& Map:Config->Gameplay->GetMappings())
                if (Map.Action==Config->Action(TEXT("Rock")) && !Map.Key.IsGamepadKey()) { Rock=Map.Key; break; }
            if (!Rock.IsValid() || Enemies.Num()!=5) return Fail(TEXT("Missing keyboard rock action or five enemies"));
            WalkStart=Hero->GetActorLocation();
            Input(EKeys::W,true);
            bWalking=true;
            ++Step;
            return false;
        }
        if (Step==1)
        {
            if (!View.threatDiscoveredAt) return false;
            Release();
            if (View.firstAttackAt || View.magicUsed || View.swordUsed)
                return Fail(FString::Printf(TEXT("Discovery must precede combat: discovered=%.6f firstAttack=%.6f magic=%d sword=%d"),
                    View.threatDiscoveredAt->engineWorldSeconds,
                    View.firstAttackAt ? View.firstAttackAt->engineWorldSeconds : -1.,
                    int32(View.magicUsed),int32(View.swordUsed)));
            ++Step;
        }
        if (Step==2)
        {
            ACharacter* Closest=nullptr;
            LastLiving=0;
            for (const auto& Enemy:Enemies)
            {
                if (!Enemy.IsValid()) return Fail(TEXT("Enemy retired before verifying the rescue"));
                if (!Alive(Enemy.Get())) continue;
                ++LastLiving;
                if (!Closest || Hero->GetDistanceTo(Enemy.Get())<Hero->GetDistanceTo(Closest)) Closest=Enemy.Get();
            }
            if (!Alive(Child.Get()) || !Alive(Hero)) return Fail(TEXT("A protected actor died"));
            if (View.phase==Phase::Rescue)
            {
                if (!bObservedFlight && Attempts && FlightCheckFailed(*Hero,Key)) return true;
                if (!Closest || !PC->HasGameplayControl() || !Hero->CanPlay()) { Release(); return false; }
                Aim(*PC,*Hero,*Closest);
                if (!bCharging && World.Clock.seconds<NextCast) return false;
                if (bCharging && PC->IsAiming(EPlayerAttack::Rock))
                {
                    ++Attempts;
                    NextCast=World.Clock.seconds+.065;
                }
                bCharging=!bCharging;
                Input(Rock,bCharging);
                return false;
            }
            Release();
            if (!bObservedFlight) return Fail(TEXT("No in-flight rock observed with a published navigation revision"));
            if (View.phase!=Phase::TimeSkip || LastLiving || Attempts<5 || !View.firstAttackAt ||
                !View.magicUsed || View.swordUsed || Hero->CanPlay() ||
                Host->LockedRescueMethod(Director.Get(),View.runId)!=experiment::RescueMethod::Magic)
                return Fail(TEXT("Five lethal impacts must lock magic and close gameplay before the time skip"));
            Test.AddInfo(FString::Printf(TEXT("Five goblins down, player and child alive after %d casts"),Attempts));
            if (bStopAtSkip) return true;
            ++Step;
        }
        if (Step==3)
        {
            if (View.phase==Phase::TimeSkip)
            {
                TransitionTrace.Observe(*Hero->GetWorld(),World.Token);
                if (Hero->CanPlay() || View.revisitStartedAt) return Fail(TEXT("Gameplay reopened during settlement"));
                const auto* Presentation=Director->GetPresentation();
                if (!Presentation) return Fail(TEXT("No transition presentation"));
                if (World.Token && Presentation->IsCovered(World.Token,Key.RecoveryGeneration+1))
                    bCovered=true;
                if (bCovered && World.Lease.Epoch==2 && World.Mode==EEnvironmentMode::Standby &&
                    Environment->ReadOutcome() && Era->GetStage()==EEnvironmentStage::Ready &&
                    !Presentation->IsCovered(World.Token,Key.RecoveryGeneration+1)) bRevealing=true;
                return false;
            }
            TransitionTrace.Report(Test);
            if (View.phase!=Phase::Revisit || !View.revisitStartedAt || !bRevealing)
                return Fail(TEXT("Missing painted cover or town reveal before revisit"));
            if (!Hero->CanPlay() || !PC->HasGameplayControl() || !Recovery->AllowsGameplay()) return false;
            const auto* Layout=Director->GetRevisitLayout();
            const auto* Town=Layout ? Layout->CapturePreparedLayout() : nullptr;
            const auto* Result=Environment->ReadOutcome();
            const auto Feet=Hero->GetActorLocation()-
                Hero->GetActorUpVector()*Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            if (!Result || Result->key.epoch!=1 || Result->clock.rainEvents!=2 ||
                Result->clock.schedule!=experiment::RainSchedule::Rescue ||
                World.Lease.Epoch!=2 || World.Clock.schedule!=experiment::RainSchedule::None || World.Clock.rainEvents ||
                World.Mode!=EEnvironmentMode::Live || Era->GetStage()!=EEnvironmentStage::Open ||
                !Director->GetWorldNavigation()->GetPublishedRevision()) return Fail(TEXT("Weather or navigation incomplete"));
            if (!Town || Town->Job.Branch!=experiment::RescueMethod::Magic || !Layout->ValidateBindings() ||
                !Director->GetPresentation()->CaptureViewportGeneration() ||
                !Hero->PlayerMovement()->IsMotionGrounded() || !Feet.Equals(Town->PlayerFeet.GetLocation(),5.))
                return Fail(TEXT("Town layout, revealed view or grounded spawn is invalid"));
            if (Child.IsValid() || AI->IsReady() || AI->GetChild() || !AI->GetGoblins().IsEmpty() ||
                Enemies.ContainsByPredicate([](const auto& A){return A.IsValid();}) || !Combat->IsCombatReady() ||
                !Hero->ConsumeAttack.IsBoundToObject(Combat) || !Combat->FindWeapon(Key) ||
                Combat->GetCheckpointParticipant().NextProjectile()!=2000000)
                return Fail(TEXT("Rescue actors still live or town combat not rebound"));
            Deadline=FPlatformTime::Seconds()+15.;
            ++Step;
            return false;
        }
        const auto Next=Combat->GetCheckpointParticipant().NextProjectile();
        if (Next==2000000)
        {
            // Entering the town may immediately close admission for a save.
            // A focus interruption invalidates a held gesture. Release it and
            // start a new physical press after the controller has reopened.
            if (!PC->HasGameplayControl() || !Hero->CanPlay() || !Recovery->AllowsGameplay())
            {
                Release();
                InputFrame=GFrameCounter;
                return false;
            }
            if (GFrameCounter<=InputFrame+2) return false;
            InputFrame=GFrameCounter;
            if (!bCharging)
            {
                Input(Rock,true);
                bCharging=true;
                return false;
            }
            if (PC->IsAiming(EPlayerAttack::Rock)) Step=5;
            Release();
            return false;
        }
        if (Step!=5 || Next!=2000001) return Fail(TEXT("Expected one confirmed shot from town controls"));
        if (!PC->HasGameplayControl() || !Recovery->AllowsGameplay()) return false;
        Test.TestTrue(TEXT("Town cast advances the new era without reporting another rescue action"),
            View.phase==Phase::Revisit && View.magicUsed && !View.swordUsed && PC->HasGameplayControl() &&
            World.Clock.seconds>0. && World.Clock.rainEvents==0 &&
            Host->LockedRescueMethod(Director.Get(),View.runId)==experiment::RescueMethod::Magic);
        return true;
    }
};
}

bool QueueMagicRescueVictory(FAutomationTestBase& Test,AExperimentWorldDirector& Director)
{
    ADD_LATENT_AUTOMATION_COMMAND(FPlayMagicRescue(Test,Director));
    return true;
}

bool QueueMagicRescueToSkip(FAutomationTestBase& Test,AExperimentWorldDirector& Director)
{
    ADD_LATENT_AUTOMATION_COMMAND(FPlayMagicRescue(Test,Director,true));
    return true;
}

bool FCombatVictoryCheck::RunTest(const FString&)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || !World->IsGameWorld()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
            return QueueMagicRescueVictory(*this,**It);
    }
    AddError(TEXT("A normal gameplay viewport is required"));
    return false;
}
#endif
