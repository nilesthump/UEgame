#if WITH_DEV_AUTOMATION_TESTS
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "experiment/Checkpoint/CheckpointClockRules.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerClockCheck,"UEgame.B05.World.RestoredAimClock",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FPlayerClockCheck::RunTest(const FString&)
{
    UWorld* World=nullptr;
    for (const auto& Ctx:GEngine->GetWorldContexts()) if (Ctx.WorldType==EWorldType::Game) World=Ctx.World();
    auto* Map=LoadObject<USphericalWorldConfig>(nullptr,TEXT("/Game/UEgame/World/Spherical/DA_SphericalWorld.DA_SphericalWorld"));
    auto* Config=LoadObject<UExperimentPlayerConfig>(nullptr,TEXT("/Game/UEgame/Player/DA_ExperimentPlayer.DA_ExperimentPlayer"));
    if (!TestTrue(TEXT("The game can load the authored player and spherical configuration"),World && Map && Config)) return false;
    auto* Root=World->SpawnActor<ASphericalWorldRoot>(FVector(200000,-210000,130000),FRotator::ZeroRotator);
    if (!Root) return false;
    ON_SCOPE_EXIT { Root->Destroy(); };
    if (!Root->InitializeSpatial(Map)) return false;
    Root->BindCheckpointRun(51,0);
    const auto* Frame=Root->GetResolvedFrame();
    if (!Frame) return false;
    const auto Place=FSphericalDataMapper::Centimeters(Frame->centerMeters)+
        FSphericalDataMapper::ToVector(Frame->up)*(Frame->radiusMeters*100.+110.);
    auto* Pawn=World->SpawnActor<AExperimentCharacter>(Place,FRotator::ZeroRotator);
    if (!Pawn) return false;
    ON_SCOPE_EXIT { Pawn->Destroy(); };
    auto* PC=World->SpawnActor<AExperimentPlayerController>();
    if (!PC) return false;
    ON_SCOPE_EXIT { PC->UnPossess(); PC->Destroy(); };
    PC->Possess(Pawn);
    PC->SetViewTarget(Pawn);
    auto* Cam=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
    if (!TestNotNull(TEXT("A second real controller owns its normal camera manager"),Cam)) return false;
    Cam->bUseClientSideCameraUpdates=false;

    using namespace experiment::checkpoint;
    auto& Space=Root->GetCheckpointParticipant();
    const FSphericalMotionKey Before{51,91,1,Root->GetSpatialRevision(),0};
    const double ProcessNow=World->GetTimeSeconds();
    if (!Pawn->ResetForRun(Before,*Root,*Config,[]{return true;},[World]{return World->GetTimeSeconds();})) return false;
    Pawn->SampleStatus.BindLambda([](const FSphericalMotionKey&) { return FPlayerCombatStatus{true,false}; });
    Pawn->SampleCombat.BindLambda([](const FSphericalMotionKey&) { return FPlayerCombatSnapshot{true,false,true,{}}; });
    Pawn->ConsumeAttack.BindLambda([](const FPlayerAttackIntent&) { return true; });
    Pawn->ConsumeLanding.BindLambda([](const FPlayerLanding&) {});
    Cam->UpdateCamera(.016f);
    if (!TestTrue(TEXT("The initial final view is qualified by its current run"),Cam->GetFinalAim() && Cam->GetFinalAim()->Binding==Before)) return false;
    const CaptureBarrier Cut{51,0,4,5,0,ProcessNow};
    const auto Version=Space.GetVersion();
    const CheckpointManifest Manifest{Cut,Before.SpatialRevision,{&Version,1},{}};
    FreezeProof Proof;
    if (Space.FreezeForCapture(Cut,Proof)!=StepResult::Done) return false;
    const auto Captured=Space.CaptureCheckpointValue(Manifest,Proof);
    Space.ReleaseFreeze(Cut);
    const RestoreKey Target{51,Cut.captureId,6,1,7};
    if (!Captured || Space.CancelAndDrain(Target)!=StepResult::Done) return false;
    Cam->UpdateCamera(.016f);
    TestFalse(TEXT("An old camera drops the frame while its actual spatial generation is invalid"),Cam->GetFinalAim().IsSet());
    if (Space.RestoreCheckpointValue(*Captured,Manifest,Target)!=StepResult::Done || Space.RebuildBindings(Target)!=StepResult::Done) return false;
    const CheckpointClockMapping Mapping{{ProcessNow,0.},{731.25,0.}};
    const FSphericalMotionKey After{51,91,2,Before.SpatialRevision,1};
    const auto Branch=[Mapping,World]() -> std::optional<double> {
        const auto Moment=Mapping.Map({World->GetTimeSeconds(),0.});
        return Moment ? std::optional<double>(Moment->engineWorldSeconds) : std::nullopt;
    };
    if (!Pawn->ResetForRun(After,*Root,*Config,[]{return true;},Branch)) return false;
    TestTrue(TEXT("The same Pawn does not inherit combat queries or consumers from the revoked spatial generation"),
        !Pawn->SampleCombat.IsBound() && !Pawn->SampleStatus.IsBound() &&
        !Pawn->ConsumeAttack.IsBound() && !Pawn->ConsumeLanding.IsBound());
    const auto First=Pawn->OrderOccurrence();
    Cam->UpdateCamera(.016f);
    const auto Second=Pawn->OrderOccurrence();
    const auto Aim=Cam->GetFinalAim();
    return TestTrue(TEXT("Recovered final POV and physical occurrences sample the same branch clock without consuming an input order"),
        Aim.IsSet() && Aim->Binding==After && Aim->WorldSeconds==731.25 && Aim->WorldSeconds!=World->GetTimeSeconds() &&
        First.Seconds==Aim->WorldSeconds && Second.Seconds==Aim->WorldSeconds && Second.Order==First.Order+1);
}
#endif
