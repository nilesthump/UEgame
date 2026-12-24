#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Combat/RescueTransitionTrace.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalWorldRoot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSwordVictoryCheck,"UEgame.B06.World.SwordRescueVictory",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMixedVictoryCheck,"UEgame.B06.World.MixedRescueVictory",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
class FPlayMeleeRescue final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    FRescueTransitionTrace TransitionTrace;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<ACharacter> Child;
    TArray<TWeakObjectPtr<ACharacter>> Enemies;
    FKey Sword,Rock;
    const bool bMixed;
    const double Deadline=FPlatformTime::Seconds()+70.;
    int32 Stage{},Living{5},RockKills{},Slashes{};
    bool bForward{},bSword{},bRock{},bSawTown{};
    double NextAttack{},Nearest{},NextProgressCheck{};
    FVector LastPosition{},LastTarget{};

    void SetKey(FKey Key,bool& Held,bool bPress)
    {
        if (Held==bPress) return;
        auto* V=Director.IsValid() ? Director->GetWorld()->GetGameViewport() : nullptr;
        if (!V || !V->Viewport) return;
        V->InputKey(FInputKeyEventArgs::CreateSimulated(Key,bPress ? IE_Pressed : IE_Released,bPress ? 1.f : 0.f,
            0,FInputDeviceId::CreateFromInternalId(0),false,V->Viewport));
        Held=bPress;
    }

    void Release()
    {
        SetKey(EKeys::W,bForward,false);
        SetKey(Sword,bSword,false);
        SetKey(Rock,bRock,false);
    }

    void AbortInput()
    {
        if (!bForward && !bSword && !bRock) return;
        auto* World=Director.IsValid() ? Director->GetWorld() : nullptr;
        auto* PC=World ? Cast<AExperimentPlayerController>(World->GetFirstPlayerController()) : nullptr;
        if (!IsValid(PC)) return;
        PC->InterruptPlayerInput(EPlayerInterruption::Focus);
        Release();
    }

    bool Fail(const FString& Detail)
    {
        TransitionTrace.Report(Test);
        AbortInput();
        Test.AddError(FString::Printf(TEXT("Melee rescue mixed=%d stage=%d living=%d rockKills=%d "
            "swings=%d nearestCm=%.1f %s"),bMixed,Stage,Living,RockKills,Slashes,Nearest,*Detail));
        return true;
    }

    static bool Alive(ACharacter* Actor)
    {
        auto* Health=IsValid(Actor) ? Actor->FindComponentByClass<UExperimentCombatantComponent>() : nullptr;
        return Health && Health->IsAlive();
    }

    ACharacter* PickTarget(AExperimentCharacter& Player)
    {
        ACharacter* Pick=nullptr;
        Living=0;
        for (const auto& Enemy:Enemies)
        {
            if (!Alive(Enemy.Get())) continue;
            ++Living;
            const double D=Player.GetDistanceTo(Enemy.Get());
            if (!Pick || D<Nearest) { Pick=Enemy.Get(); Nearest=D; }
        }
        return Pick;
    }

    FVector Approach(AExperimentCharacter& Hero,const ACharacter& Target,FVector Up,FVector Toward) const
    {
        const FVector Start=Hero.GetActorLocation();
        const FVector ChildDelta=FVector::VectorPlaneProject(Child->GetActorLocation()-Start,Up);
        const auto Distance=ChildDelta.Size();
        // The last opponent can stand on the other side of the child. Arc
        // around them until the sword can reach from outside the child's body.
        const auto Inward=ChildDelta.GetSafeNormal();
        // Test only the walk up to sword range, not a ray through the enemy.
        const double WalkCm=FMath::Max(0.,FVector::VectorPlaneProject(
            Target.GetActorLocation()-Start,Up).Size()-155.);
        const double Along=FMath::Clamp(ChildDelta.Dot(Toward),0.,WalkCm);
        if (Distance<230.) Toward=-Inward;
        else if (Distance<390. && Nearest>180. && (ChildDelta-Along*Toward).Size()<230.)
        {
            // A fixed orbit can take us away from the last pursuer indefinitely.
            auto Side=FVector::CrossProduct(Up,Inward);
            if (Side.Dot(Toward)<0.) Side=-Side;
            Toward=(Side+Inward*FMath::Clamp((Distance-280.)/100.,-.6,.8)).GetSafeNormal();
        }
        // Fallen enemies retain their real capsules. Probe a short fan for
        // clearance, then use only camera orientation and forward input.
        FCollisionQueryParams Query(SCENE_QUERY_STAT(MeleeApproach),false,&Hero);
        Query.AddIgnoredActor(&Target);
        const auto Shape=FCollisionShape::MakeSphere(Hero.GetCapsuleComponent()->GetScaledCapsuleRadius()-2.f);
        for (double Angle:{0.,35.,65.,90.,115.,145.,-35.,-65.,-90.,-115.,-145.,180.})
        {
            const auto Direction=Toward.RotateAngleAxis(Angle,Up);
            if (Distance<260. && Direction.Dot(Inward)>.1) continue;
            if (!Hero.GetWorld()->SweepTestByChannel(Start,Start+Direction*144.,FQuat::Identity,ECC_Pawn,Shape,Query))
                return Direction;
        }
        return -Toward;
    }

    void PlayAttack(AExperimentPlayerController& PC,AExperimentCharacter& Hero,
        const ACharacter& Target,double Now)
    {
        const auto Up=Hero.GetActorUpVector();
        const auto To=Target.GetActorLocation()-Hero.GetActorLocation();
        LastTarget=Target.GetActorLocation();
        if (bMixed && !RockKills)
        {
            // Fire a single round at a time. Wait beyond its transit time so
            // the first casualty is observed before the first sword press.
            SetKey(EKeys::W,bForward,false);
            const auto Lead=FMath::Clamp((Nearest-60.)/2600.,0.,.38);
            const auto Aim=FVector::VectorPlaneProject(To+Target.GetVelocity()*Lead,Up);
            PC.SetControlRotation(Aim.Rotation());
            if (bRock)
            {
                const bool bAimed=PC.IsAiming(EPlayerAttack::Rock);
                SetKey(Rock,bRock,false);
                if (bAimed) NextAttack=Now+FMath::Max(.45,Nearest/2600.+.15);
            }
            else if (Now>=NextAttack) SetKey(Rock,bRock,true);
            return;
        }

        // Approach the nearest living threat. All hit selection remains in
        // the sword sweep and the ordinary combat contact solver.
        const double ChildRange=Hero.GetDistanceTo(Child.Get());
        const bool bApproach=Nearest>166. || ChildRange<223.;
        const auto Aim=FVector::VectorPlaneProject(To,Up).GetSafeNormal();
        const auto Heading=bApproach ? Approach(Hero,Target,Up,Aim) : Aim;
        PC.SetControlRotation(Heading.Rotation());
        bool bRearm=false;
        if (Now>=NextProgressCheck)
        {
            bRearm=bForward && Hero.GetActorLocation().Equals(LastPosition,10.);
            LastPosition=Hero.GetActorLocation();
            NextProgressCheck=Now+.45;
        }
        SetKey(EKeys::W,bForward,bApproach && !bRearm);
        if (bSword) SetKey(Sword,bSword,false);
        else if (Now>=NextAttack && ChildRange>215. && Heading.Dot(Aim)>.95 && (!Slashes || Nearest<250.))
        {
            SetKey(Sword,bSword,true);
            ++Slashes;
            NextAttack=Now+.225;
        }
    }

public:
    FPlayMeleeRescue(FAutomationTestBase& In,AExperimentWorldDirector& World,bool bUseRock)
        : Test(In),Director(&World),bMixed(bUseRock) {}
    ~FPlayMeleeRescue() { AbortInput(); }

    bool Update() override
    {
        using Phase=experiment::ExperimentPhase;
        using Method=experiment::RescueMethod;
        const auto Branch=bMixed ? Method::Mixed : Method::Sword;
        auto* D=Director.Get();
        if (!D) return Fail(TEXT("Lost world"));
        auto* Host=D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* Recovery=Host ? Host->GetRecoveryCoordinator() : nullptr;
        auto* PC=Cast<AExperimentPlayerController>(D->GetWorld()->GetFirstPlayerController());
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* AI=D->GetEncounter();
        auto* Combat=D->GetCombatWorld();
        auto* Weather=D->GetEnvironment();
        if (!Recovery || !Hero || !AI || !Combat || !Weather || !Host->View()) return Fail(TEXT("Missing gameplay"));
        const auto View=Host->View().GetValue();
        const auto& Era=Weather->ReadEnvironment();
        if (View.phase==Phase::Ended || FPlatformTime::Seconds()>Deadline ||
            Recovery->GetState()==EExperimentRecoveryState::RecoveryPaused)
            return Fail(FString::Printf(TEXT("phase=%d player=%s alive=%d child=%d sword=%d magic=%d "
                "epoch=%llu time=%.2f target=%d enemy=%s childCm=%.1f speed=%.1f %s"),
                int32(View.phase),*Hero->GetActorLocation().ToCompactString(),
                Alive(Hero),Alive(Child.Get()),View.swordUsed,View.magicUsed,Era.Lease.Epoch,Era.Clock.seconds,
                int32(AI->ReadTarget().target),*LastTarget.ToCompactString(),
                Child.IsValid() ? Hero->GetDistanceTo(Child.Get()) : -1.,Hero->GetVelocity().Size(),
                *Recovery->GetLastDiagnostic()));
        if (Stage==0)
        {
            if (!PC->HasGameplayControl() || !Hero->CanPlay() || !Hero->PlayerMovement()->IsMotionGrounded())
                return false;
            if (View.phase!=Phase::Rescue || !AI->IsReady() || View.threatDiscoveredAt || !Alive(AI->GetChild()))
                return Fail(TEXT("A new rescue is required"));
            Child=AI->GetChild();
            for (auto* Enemy:AI->GetGoblins()) if (Alive(Enemy)) Enemies.Add(Enemy);
            const auto* Config=Hero->GetPlayerConfig();
            for (const auto& Map:Config->Gameplay->GetMappings())
            {
                if (Map.Key.IsGamepadKey()) continue;
                if (Map.Action==Config->Action(TEXT("Horizontal"))) Sword=Map.Key;
                if (Map.Action==Config->Action(TEXT("Rock"))) Rock=Map.Key;
            }
            if (Enemies.Num()!=5 || !Sword.IsValid() || (bMixed && !Rock.IsValid()))
                return Fail(TEXT("Missing keyboard or mouse mapping or incomplete roster"));
            ++Stage;
        }
        if (Stage<=2 && View.phase==Phase::Rescue)
        {
            if (!Hero->CanPlay() || !PC->HasGameplayControl()) { Release(); return false; }
            if (Stage==1)
            {
                if (!View.threatDiscoveredAt) { SetKey(EKeys::W,bForward,true); return false; }
                if (View.firstAttackAt || View.magicUsed || View.swordUsed)
                    return Fail(TEXT("Attacked before observing the encounter"));
                ++Stage;
            }
            auto* Target=PickTarget(*Hero);
            if (!Target) { Release(); return false; }
            if (bMixed && !RockKills && Living<5)
            {
                if (!View.magicUsed || View.swordUsed || bRock)
                    return Fail(TEXT("The first kill must come from a released rock"));
                RockKills=5-Living;
                NextAttack=0;
            }
            PlayAttack(*PC,*Hero,*Target,Era.Clock.seconds);
            return false;
        }
        if (Stage==2)
        {
            Release();
            if (View.phase!=Phase::TimeSkip || PickTarget(*Hero) || !Alive(Hero) || !Alive(Child.Get()) ||
                Enemies.ContainsByPredicate([](const auto& Actor){return !Actor.IsValid();}) ||
                !View.firstAttackAt || !Slashes || !View.swordUsed || View.magicUsed!=bMixed ||
                (bMixed && (RockKills!=1 || Combat->GetCheckpointParticipant().NextProjectile()<1000001)) ||
                Host->LockedRescueMethod(D,View.runId)!=Branch)
                return Fail(TEXT("The observed kills did not select the expected rescue branch"));
            Test.AddInfo(bMixed ? TEXT("Protected the child after one rock kill and a switch to sword attacks") :
                TEXT("Protected the child using only sword attacks"));
            ++Stage;
        }
        if (View.phase==Phase::TimeSkip)
        {
            TransitionTrace.Observe(*Hero->GetWorld(),Era.Token);
            if (Hero->CanPlay()) return Fail(TEXT("Gameplay opened under cover"));
            if (Era.Lease.Epoch==2 && Era.Mode==EEnvironmentMode::Standby && Weather->ReadOutcome()) bSawTown=true;
            return false;
        }
        TransitionTrace.Report(Test);
        if (!PC->HasGameplayControl() || !Hero->CanPlay() || !Recovery->AllowsGameplay()) return false;
        const auto* Layout=D->GetRevisitLayout();
        const auto* Town=Layout ? Layout->CapturePreparedLayout() : nullptr;
        if (View.phase!=Phase::Revisit || !View.revisitStartedAt || !bSawTown || !Town ||
            Town->Job.Branch!=Branch || !D->GetPresentation()->CaptureViewportGeneration() ||
            !Combat->IsCombatReady() || !Combat->FindWeapon(Hero->PlayerMovement()->GetMotionKey()) ||
            AI->IsReady() || Child.IsValid() || !AI->GetGoblins().IsEmpty() || Era.Mode!=EEnvironmentMode::Live ||
            Era.Clock.schedule!=experiment::RainSchedule::None || Host->LockedRescueMethod(D,View.runId)!=Branch)
            return Fail(TEXT("The selected town branch is not playable"));
        return true;
    }
};

AExperimentWorldDirector* MeleeWorld()
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || !World->IsGameWorld()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It) return *It;
    }
    return nullptr;
}
}

bool QueueSwordRescueVictory(FAutomationTestBase& Test,AExperimentWorldDirector& Director)
{
    ADD_LATENT_AUTOMATION_COMMAND(FPlayMeleeRescue(Test,Director,false));
    return true;
}

bool QueueMixedRescueVictory(FAutomationTestBase& Test,AExperimentWorldDirector& Director)
{
    ADD_LATENT_AUTOMATION_COMMAND(FPlayMeleeRescue(Test,Director,true));
    return true;
}

bool FSwordVictoryCheck::RunTest(const FString&)
{
    if (auto* D=MeleeWorld()) return QueueSwordRescueVictory(*this,*D);
    AddError(TEXT("A normal gameplay viewport is required"));
    return false;
}

bool FMixedVictoryCheck::RunTest(const FString&)
{
    if (auto* D=MeleeWorld()) return QueueMixedRescueVictory(*this,*D);
    AddError(TEXT("A normal gameplay viewport is required"));
    return false;
}
#endif
