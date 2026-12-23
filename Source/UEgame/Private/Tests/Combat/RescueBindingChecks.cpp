#if WITH_DEV_AUTOMATION_TESTS
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalWorldRoot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRescueBindingCheck,"UEgame.B07.World.RescueBinding",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
class FExerciseRescueBinding final : public IAutomationLatentCommand
{
public:
    FExerciseRescueBinding(FAutomationTestBase& In,AExperimentWorldDirector& World)
        : Test(In),Director(&World),Deadline(FPlatformTime::Seconds()+80.) {}
    ~FExerciseRescueBinding()
    {
        if (bMoving) Walk(false);
    }
    bool Update() override
    {
        using State=EExperimentRecoveryState;
        if (!Director.IsValid()) return Fail(TEXT("Director lost"));
        auto* Host=Director->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* Recovery=Host ? Host->GetRecoveryCoordinator() : nullptr;
        auto* PC=Cast<AExperimentPlayerController>(Director->GetWorld()->GetFirstPlayerController());
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* AI=Director->GetEncounter();
        auto* Combat=Director->GetCombatWorld();
        if (!Hero || !Recovery || !AI || !Combat || !Host->View()) return Fail(TEXT("Missing gameplay owners"));
        const auto View=Host->View().GetValue();
        const auto Key=Hero->PlayerMovement()->GetMotionKey();
        if (FPlatformTime::Seconds()>Deadline || Recovery->GetState()==State::RecoveryPaused)
            return Fail(*FString::Printf(TEXT("recovery=%d phase=%d ready=%d x=%.1f %s"),
                int32(Recovery->GetState()),int32(View.phase),AI->IsReady(),Hero->GetActorLocation().X,
                *Recovery->GetLastDiagnostic()));
        switch (Step)
        {
        case 0:
            if (!Hero->CanPlay() || !Hero->PlayerMovement()->IsMotionGrounded()) return false;
            if (!Test.TestTrue(TEXT("The normal map starts outside discovery with the complete encounter"),
                View.phase==experiment::ExperimentPhase::Rescue && !View.threatDiscoveredAt &&
                AI->IsReady() && AI->GetGoblins().Num()==5 && AI->GetChild() &&
                Hero->ConsumeAttack.IsBoundToObject(Combat) && Combat->FindWeapon(Key) &&
                AI->ReadTarget().target==experiment::EncounterTarget::Child)) return true;
            Walk(true);
            ++Step;
            break;
        case 1:
            if (!View.threatDiscoveredAt) return false;
            Walk(false);
            if (!Test.TestTrue(TEXT("Approach and sight discover danger without recording an attack"),
                !View.firstAttackAt && !View.swordUsed && !View.magicUsed)) return true;
            ++Step;
            break;
        case 2:
            if (!Hero->GetVelocity().IsNearlyZero(.1) || !Recovery->AllowsGameplay()) return false;
            if (!Recovery->RequestCheckpoint()) return Fail(TEXT("Joint capture refused"));
            OldChild=AI->GetChild();
            OldGeneration=Key.RecoveryGeneration;
            for (auto* Actor:AI->GetGoblins()) Locations.Add(Actor->GetActorLocation());
            Host->PumpCheckpoint(Director.Get());
            ++Step;
            break;
        case 3:
        {
            if (!Recovery->AllowsGameplay()) return false;
            auto* Surface=Director->GetSpatialRoot()->FindComponentByClass<UStaticMeshComponent>();
            if (!Surface || !Recovery->RequestCheckpoint()) return Fail(TEXT("Fault injection unavailable"));
            const auto Previous=Surface->GetCollisionResponseToChannel(ECC_Pawn);
            Surface->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
            Host->PumpCheckpoint(Director.Get());
            Surface->SetCollisionResponseToChannel(ECC_Pawn,Previous);
            if (Recovery->GetState()!=State::RecoveryPaused || !Recovery->RequestRecovery())
                return Fail(TEXT("No recovery after failed floor proof"));
            ++Step;
            break;
        }
        case 4:
        {
            if (Recovery->GetState()!=State::Activate) return false;
            auto Actors=AI->GetGoblins();
            if (!Test.TestTrue(TEXT("Restored actors are bound before activation with the original observation"),
                !OldChild.IsValid() && AI->IsReady() && Actors.Num()==5 && Locations.Num()==5 &&
                View.threatDiscoveredAt && Key.RecoveryGeneration>OldGeneration &&
                Hero->ConsumeAttack.IsBoundToObject(Combat) && Combat->FindWeapon(Key) &&
                Director->GetSnapshotComponent()->VerifyRestoredCut(true))) return true;
            for (int32 I=0;I<5;++I)
                if (!Test.TestTrue(TEXT("Each restored goblin matches the committed pose"),
                    Actors[I]->GetActorLocation().Equals(Locations[I],.05))) return true;
            ++Step;
            break;
        }
        case 5:
            if (!Recovery->AllowsGameplay() || !Hero->CanPlay()) return false;
            Test.TestTrue(TEXT("The restored rescue resumes with the group targeting the child"),
                PC->HasGameplayControl() && AI->IsReady() && AI->ReadTarget().target==experiment::EncounterTarget::Child);
            return true;
        }
        return false;
    }
private:
    void Walk(bool bDown)
    {
        auto* View=Director.IsValid() ? Director->GetWorld()->GetGameViewport() : nullptr;
        if (!View || !View->Viewport) return;
        bMoving=bDown;
        View->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,bDown?IE_Pressed:IE_Released,bDown?1.f:0.f,
            0,FInputDeviceId::CreateFromInternalId(0),false,View->Viewport));
    }
    bool Fail(const TCHAR* Reason)
    {
        Test.AddError(FString::Printf(TEXT("Rescue binding stage %d: %s"),Step,Reason));
        return true;
    }
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<ACharacter> OldChild;
    TArray<FVector> Locations;
    double Deadline;
    uint64 OldGeneration{};
    int32 Step{};
    bool bMoving{};
};
}

bool FRescueBindingCheck::RunTest(const FString&)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || !World->IsGameWorld()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FExerciseRescueBinding(*this,**It));
            return true;
        }
    }
    AddError(TEXT("A normal gameplay viewport is required"));
    return false;
}
#endif
