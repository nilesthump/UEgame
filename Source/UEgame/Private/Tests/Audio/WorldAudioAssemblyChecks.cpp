#if WITH_DEV_AUTOMATION_TESTS
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldAudioAssemblyCheck,"UEgame.B11.Audio.WorldAssembly",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
// Observe the actual Director submission. No direct producer calls, injected
// contacts, fixture waves or claims about the listener's hardware.
class FDriveAudioScene final : public IAutomationLatentCommand
{
    using Cue=EWorldAudioCue;
    using Domain=EWorldAudioDomain;
    enum class EStep { Ready, Still, Walk, Jump, Land, Aim, Release, Tail };
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    EStep Step=EStep::Ready;
    FKey Held;
    uint64 LastFrame{};
    int32 Frames{},Steps{},Jumps{},Landings{},Casts{};
    bool bFlight{};
    const double Deadline=FPlatformTime::Seconds()+45.;

    void Hold(FKey Key=FKey())
    {
        auto* View=Director.IsValid() ? Director->GetWorld()->GetGameViewport() : nullptr;
        if (!View || !View->Viewport || Held==Key) return;
        auto Send=[View](FKey Button,bool bPressed) {
            View->InputKey(FInputKeyEventArgs::CreateSimulated(Button,bPressed ? IE_Pressed : IE_Released,
                bPressed ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,View->Viewport));
        };
        if (Held.IsValid()) Send(Held,false);
        Held=Key;
        if (Held.IsValid()) Send(Held,true);
    }

    bool Fail(const TCHAR* Why)
    {
        Hold();
        Test.AddError(FString::Printf(TEXT("%s stage=%d steps=%d jumps=%d landings=%d casts=%d flight=%d"),
            Why,int32(Step),Steps,Jumps,Landings,Casts,bFlight));
        return true;
    }
public:
    FDriveAudioScene(FAutomationTestBase& In,AExperimentWorldDirector& Scene) : Test(In),Director(&Scene) {}
    ~FDriveAudioScene() { Hold(); }

    bool Update() override
    {
        auto* D=Director.Get();
        auto* PC=D ? Cast<AExperimentPlayerController>(D->GetWorld()->GetFirstPlayerController()) : nullptr;
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        if (!Hero || FPlatformTime::Seconds()>Deadline) return Fail(TEXT("Missing player or audio timeout"));
        const auto& Frame=D->GetWorldAudio()->GetCommittedFrame();
        if (!Frame.Serial || Frame.Serial==LastFrame || !D->GetCombatWorld()->IsCombatReady()) return false;
        LastFrame=Frame.Serial;
        const auto Key=Hero->PlayerMovement()->GetMotionKey();
        if (!Frame.bAudible || Frame.World!=FWorldAudioBinding{Key.Run,1,Key.RecoveryGeneration} ||
            !Frame.Loops.ContainsByPredicate([](const FWorldAudioLoop& L) {
                return L.Source.Domain==Domain::World && L.Cue==WorldAudioCueId(Cue::ForestBed);
            })) return Fail(TEXT("Missing current rescue soundscape"));
        if (Step==EStep::Ready)
        {
            if (!PC->HasGameplayControl() || !Hero->CanPlay() || !Hero->PlayerMovement()->IsMotionGrounded()) return false;
            for (const auto DomainId:{Domain::Movement,Domain::Combat,Domain::Environment,Domain::Trees})
                if (!Frame.Sources.ContainsByPredicate([&](const FWorldAudioSource& S) {
                    return S.Domain==DomainId && S.Anchor.IsValid();
                })) return Fail(TEXT("Missing live source domain"));
            Step=EStep::Still;
            return false;
        }
        for (const auto& Event:Frame.Events)
        {
            if (Event.Source.Entity!=Key.Entity) continue;
            if (Event.Source.Domain==Domain::Movement)
            {
                if (Event.Cue==WorldAudioCueId(Cue::FootstepForest)) ++Steps;
                if (Event.Cue==WorldAudioCueId(Cue::Jump)) ++Jumps;
                if (Event.Cue==WorldAudioCueId(Cue::Land)) ++Landings;
            }
            if (Event.Source.Domain==Domain::Combat && Event.Cue==WorldAudioCueId(Cue::Cast)) ++Casts;
        }
        bFlight|=Frame.Loops.ContainsByPredicate([](const FWorldAudioLoop& L) {
            return L.Source.Domain==Domain::Projectile && L.Source.Anchor.IsValid() &&
                L.Cue==WorldAudioCueId(Cue::ProjectileFlight);
        });
        if (Casts>1 || Jumps>1 || Landings>1 || Landings>Jumps ||
            ((Casts || bFlight) && Step<EStep::Release)) return Fail(TEXT("Early or repeated cue"));
        if (!Hero->CanPlay() || !PC->HasGameplayControl()) return false;
        switch (Step)
        {
        case EStep::Still:
            if (Steps || Jumps || Landings) return Fail(TEXT("Stationary player emitted movement"));
            if (++Frames>=5) { Step=EStep::Walk; Hold(EKeys::W); }
            break;
        case EStep::Walk:
            if (Steps) { Step=EStep::Jump; Hold(EKeys::SpaceBar); }
            break;
        case EStep::Jump:
            if (Jumps) { Hold(); Step=EStep::Land; }
            break;
        case EStep::Land:
            if (Landings)
            {
                PC->SetControlRotation((Hero->GetActorForwardVector()+Hero->GetActorUpVector()*.6).Rotation());
                Step=EStep::Aim;
                Hold(EKeys::One);
            }
            break;
        case EStep::Aim:
            if (PC->IsAiming(EPlayerAttack::Fireball)) { Step=EStep::Release; Hold(); }
            break;
        case EStep::Release:
            if (Casts && bFlight) { Step=EStep::Tail; Frames=0; }
            break;
        case EStep::Tail:
            if (++Frames>=8)
            {
                Test.AddInfo(TEXT("Forest, four live domains, walking, one jump/landing, release-only cast and flight"));
                return true;
            }
            break;
        default: break;
        }
        return false;
    }
};
}

bool FWorldAudioAssemblyCheck::RunTest(const FString&)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || !World->IsGameWorld()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FDriveAudioScene(*this,**It));
            return true;
        }
    }
    AddError(TEXT("Requires the normal game viewport"));
    return false;
}
#endif
