#if WITH_DEV_AUTOMATION_TESTS
#include "Combat/ExperimentCombatWorldComponent.h"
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
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeWorldComponent.h"

bool QueueMagicRescueVictory(FAutomationTestBase&,AExperimentWorldDirector&);

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownCutCheck,"UEgame.B06.World.TownCut",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
class FWalkToTreeAndCut final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    FKey Swing;
    double Deadline{},NextAttack{};
    uint64 OriginalGeometry{},OriginalNavigation{};
    int32 Swings{};
    bool bMoving{},bPressed{};

    void Input(FKey Key,bool& Held,bool bDown)
    {
        if (Held==bDown) return;
        auto* V=Director.IsValid() ? Director->GetWorld()->GetGameViewport() : nullptr;
        if (!V || !V->Viewport) return;
        V->InputKey(FInputKeyEventArgs::CreateSimulated(Key,bDown ? IE_Pressed : IE_Released,bDown ? 1.f : 0.f,
            0,FInputDeviceId::CreateFromInternalId(0),false,V->Viewport));
        Held=bDown;
    }
    void Release()
    {
        Input(EKeys::W,bMoving,false);
        Input(Swing,bPressed,false);
    }
    bool Fail(const FString& Why)
    {
        Release();
        Test.AddError(Why);
        return true;
    }
public:
    FWalkToTreeAndCut(FAutomationTestBase& In,AExperimentWorldDirector& World) : Test(In),Director(&World) {}
    ~FWalkToTreeAndCut() { Release(); }

    bool Update() override
    {
        if (Test.HasAnyErrors()) return true;
        if (!Deadline) Deadline=FPlatformTime::Seconds()+50.;
        auto* D=Director.Get();
        if (!D) return Fail(TEXT("Town owner disappeared"));
        auto* Host=D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* PC=Cast<AExperimentPlayerController>(D->GetWorld()->GetFirstPlayerController());
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* Nav=D->GetWorldNavigation();
        auto* Combat=D->GetCombatWorld();
        auto* Forest=D->GetForest();
        auto* Tree=Forest ? Cast<ATreeMaterialActor>(Forest->FindMaterialActor(1000)) : nullptr;
        if (!Host || !Host->View() || !Hero || !Nav || !Combat || !Tree || !Tree->Geometry() || !D->GetEnvironment())
            return Fail(TEXT("Missing revisit bindings"));
        const auto View=Host->View().GetValue();
        const auto& Era=D->GetEnvironment()->ReadEnvironment();
        const auto& Material=Tree->CaptureMaterial();
        const auto& K=Material.Key;
        const auto To=FVector::VectorPlaneProject(Tree->GetActorLocation()-Hero->GetActorLocation(),Hero->GetActorUpVector());
        if (View.phase!=experiment::ExperimentPhase::Revisit || View.swordUsed || !View.magicUsed ||
            Host->LockedRescueMethod(D,View.runId)!=experiment::RescueMethod::Magic ||
            Era.Lease.Epoch!=2 || Era.Clock.rainEvents || Era.Clock.schedule!=experiment::RainSchedule::None ||
            FPlatformTime::Seconds()>Deadline)
            return Fail(FString::Printf(TEXT("Town cutting: swings=%d distance=%.1f cm geometry=%llu nav=%llu sword=%d"),
                Swings,To.Size(),K.geometryRevision,Nav->GetPublishedRevision(),View.swordUsed));
        if (!PC->HasGameplayControl() || !Hero->CanPlay() || !Host->AllowsGameplay())
        {
            Release();
            return false;
        }
        if (!OriginalGeometry)
        {
            const auto* Config=Hero->GetPlayerConfig();
            for (const auto& M:Config->Gameplay->GetMappings())
                if (!M.Key.IsGamepadKey() && M.Action==Config->Action(TEXT("Horizontal"))) Swing=M.Key;
            if (!Swing.IsValid() || !Material.Wood.cuts.empty() || K.entity!=1000 ||
                !Tree->Geometry()->ValidateStagedBody(true)) return Fail(TEXT("Expected an uncut standing tree"));
            OriginalNavigation=Nav->GetPublishedRevision();
            if (!OriginalNavigation) return false;
            OriginalGeometry=K.geometryRevision;
        }
        const auto* Weapon=Combat->FindWeapon(Hero->PlayerMovement()->GetMotionKey());
        if (!Weapon || !Combat->IsCombatReady()) return Fail(TEXT("The town blade is not bound"));
        if (K.geometryRevision>OriginalGeometry)
        {
            Release();
            const auto Published=Nav->GetPublishedRevision();
            if (!Published || Published==OriginalNavigation || Weapon->ReadWeapon().Swing) return false;
            Test.TestTrue(TEXT("A physical swing changed the tree and navigation after a magic-only rescue"),
                Swings>0 && !Material.Wood.cuts.empty() && Tree->Geometry()->ValidateStagedBody(true) &&
                Tree->Geometry()->CollisionSnapshot().Revision==K.geometryRevision &&
                Nav->MatchesObstacle(K.entity,K.generation,K.geometryRevision,K.poseRevision) &&
                Hero->PlayerMovement()->IsMotionGrounded() && !View.swordUsed);
            return true;
        }
        PC->SetControlRotation(To.Rotation());
        Input(EKeys::W,bMoving,To.Size()>145.);
        if (bPressed) Input(Swing,bPressed,false);
        if (bMoving || !Hero->GetVelocity().IsNearlyZero(1.) || Era.Clock.seconds<NextAttack) return false;
        Input(Swing,bPressed,true);
        ++Swings;
        NextAttack=Era.Clock.seconds+.5;
        return false;
    }
};
}

bool FTownCutCheck::RunTest(const FString&)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || !World->IsGameWorld()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            if (!QueueMagicRescueVictory(*this,**It)) return false;
            ADD_LATENT_AUTOMATION_COMMAND(FWalkToTreeAndCut(*this,**It));
            return true;
        }
    }
    AddError(TEXT("A normal gameplay viewport is required"));
    return false;
}
#endif
