#include "Tests/Navigation/NavProbeController.h"
#include "World/Navigation/SphericalPathFollowingComponent.h"

ANavProbeController::ANavProbeController(const FObjectInitializer& Initializer)
    : Super(Initializer.SetDefaultSubobjectClass<USphericalPathFollowingComponent>(TEXT("PathFollowingComponent")))
{}

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "NavigationSystem.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Tests/Navigation/MovementProbeCharacter.h"
#include "World/Navigation/SphericalNavigationConfig.h"
#include "World/Navigation/SphericalMaterialNavigationObserver.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNavRouteChecks,"UEgame.B04.Navigation.RecastRouteAndRecovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
// The default gameplay map keeps its own Director, chart, octree and Recast.
// This tilted fixture runs in a separate engine-ticked game context.
class FNavRouteTestWorld
{
public:
    bool Start()
    {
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
        if (!World->SetGameMode(URL) || World->GetAuthGameMode()->GetClass()!=AGameModeBase::StaticClass()) return false;
        World->InitializeActorsForPlay(URL);
        FNavigationSystem::AddNavigationSystemToWorld(*World,FNavigationSystemRunMode::GameMode);
        World->BeginPlay();
        return FNavigationSystem::GetCurrent<UNavigationSystemV1>(World)!=nullptr && World->GetBegunPlay();
    }
    ~FNavRouteTestWorld()
    {
        if (!Instance.IsValid()) return;
        UWorld* Owned=Instance->GetWorld();
        if (Owned && Owned->GetBegunPlay())
        {
            Owned->BeginTearingDown();
            Owned->EndPlay(EEndPlayReason::Quit);
        }
        Instance->Shutdown();
        if (Owned) { GEngine->DestroyWorldContext(Owned); Owned->DestroyWorld(false); }
    }
    UWorld* World{};
private:
    TStrongObjectPtr<UGameInstance> Instance;
};

class FExerciseRoute final : public IAutomationLatentCommand
{
public:
    FExerciseRoute(FAutomationTestBase& InTest,TSharedRef<FNavRouteTestWorld> InWorld, ASphericalWorldRoot& Root, USphericalNavigationComponent& Nav,
        AMovementProbeCharacter& Pawn, ANavProbeController& Controller,UBoxComponent& Obstacle,FVector Start,FVector Goal)
        : Test(InTest), Fixture(MoveTemp(InWorld)), Root(&Root), Nav(&Nav), Pawn(&Pawn), Controller(&Controller), Obstacle(&Obstacle),
          Start(Start), Goal(Goal), Deadline(FPlatformTime::Seconds()+65) {}
    bool Update() override
    {
        if (!Root.IsValid() || !Nav.IsValid() || !Pawn.IsValid() || !Controller.IsValid() || (Phase<4 && !Obstacle.IsValid()))
            return Fail(TEXT("Test actor disappeared"));
        auto* Move=CastChecked<USphericalCharacterMovementComponent>(Pawn->GetCharacterMovement());
        auto* Follow=CastChecked<USphericalPathFollowingComponent>(Controller->GetPathFollowingComponent());
        if (FPlatformTime::Seconds()>Deadline || (Phase!=4 && Nav->GetBuildStatus()==ESphericalNavResult::InvalidGeometry))
            return Fail(FString::Printf(TEXT("Navigation did not finish phase %d, build status %d"),Phase,int32(Nav->GetBuildStatus())));
        if (Phase==0)
        {
            if (Nav->GetBuildStatus()!=ESphericalNavResult::Ready || !Move->IsMotionGrounded()) return false;
            const auto Binding=Nav->GetBinding();
            const auto Initial=Nav->FindRoute(Binding,87,1,1,Start,Goal,Route,Pawn.Get());
            if (!Test.TestEqual(TEXT("Explicit Recast finds initial route across the tilted cap"),int32(Initial),
                    int32(ESphericalNavResult::Ready))) return Clean();
            if (!Test.TestTrue(TEXT("Ordinary world route is ready and independent of native NavData"),
                    Route.WorldPath && !Route.WorldPath->GetNavigationDataUsed() && Route.WorldPath->GetPathPoints().Num()>2)) return Clean();
            for (const auto& Point:Route.WorldPath->GetPathPoints())
                if (!Test.TestTrue(TEXT("Recast references never enter the world path"),Point.NodeRef==INVALID_NAVNODEREF)) return Clean();
            Test.TestTrue(TEXT("The published revision belongs to this binding's completed route"),
                Route.NavRevision && Nav->GetPublishedRevision()==Route.NavRevision);
            Prior=Binding;
            Obstacle->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            const experiment::material::GeometryKey Installed{33,1,1,1};
            const FBox Bounds=Obstacle->Bounds.GetBox();
            const experiment::material::BoundsCm WorldBounds{{Bounds.Min.X,Bounds.Min.Y,Bounds.Min.Z},
                                                             {Bounds.Max.X,Bounds.Max.Y,Bounds.Max.Z}};
            const experiment::material::GeometryChange Change{std::nullopt,Installed,std::nullopt,WorldBounds};
            const experiment::material::TransactionKey Transaction{{Binding.Run,Binding.WorldGeneration,1,1,1,1,1,0,0.01},1};
            auto Resolve=[this,&Installed](const experiment::material::GeometryKey& Key,FSphericalObstacleUpdate& Out)
            { Out.Source=Obstacle.Get(); return Key==Installed; };
            FSphericalMaterialNavigationObserver Receiver(*Nav.Get(),Binding,Resolve);
            Receiver.GeometryCommitted(Transaction,{&Change,1});
            if (!Test.TestTrue(TEXT("Committed physical trunk queued for rebuild"),Receiver.WasApplied())) return Clean();
            Test.TestFalse(TEXT("The old crossing path is immediately invalid"),Nav->IsRouteCurrent(Route));
            Receiver.GeometryCommitted(Transaction,{&Change,1});
            Test.TestFalse(TEXT("Duplicate geometry revision rejected"),Receiver.WasApplied());
            FSphericalRoute WhileDirty;
            Test.TestTrue(TEXT("No pickup retry revision during an outstanding geometry change"),
                Nav->GetPublishedRevision()==0);
            Test.TestEqual(TEXT("Dirty crossing cannot be used"),int32(Nav->FindRoute(Binding,87,1,2,Start,Goal,WhileDirty,Pawn.Get())),
                           int32(ESphericalNavResult::PendingBuild));
            Phase=1;
        }
        else if (Phase==1)
        {
            if (Nav->GetBuildStatus()!=ESphericalNavResult::Ready) return false;
            FSphericalRoute Older;
            Test.TestTrue(TEXT("The completed obstacle rebuild publishes a newer retry revision"),
                Nav->GetPublishedRevision()>Route.NavRevision);
            if (!Test.TestEqual(TEXT("An older goal has a complete but delayed route"),int32(Nav->FindRoute(
                Nav->GetBinding(),87,1,1,Start,Goal,Older,Pawn.Get())),int32(ESphericalNavResult::Ready))) return Clean();
            const auto Routed=Nav->FindRoute(Nav->GetBinding(),87,1,2,Start,Goal,Route,Pawn.Get());
            if (!Test.TestEqual(TEXT("Regenerated Recast returns a route around the trunk"),int32(Routed),
                                    int32(ESphericalNavResult::Ready))) return Clean();
            const FVector Side=FSphericalDataMapper::ToVector(Root->GetResolvedFrame()->north);
            double Offset=0;
            for (const auto& P:Route.WorldPath->GetPathPoints())
                Offset=FMath::Max(Offset,FMath::Abs(FVector::DotProduct(P.Location-Start,Side)));
            Test.TestTrue(TEXT("The new route makes lateral clearance around the trunk"),Offset>175);
            Test.AddInfo(FString::Printf(TEXT("Recast world route %d vertices, lateral detour %.1f cm"),Route.WorldPath->GetPathPoints().Num(),Offset));
            const auto Revision=Move->GetMotionKey().BindingRevision;
            Test.TestTrue(TEXT("The live route qualifies before the collision change"),Nav->CanAcceptRoute(Route,*Pawn.Get(),Revision));
            Obstacle->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
            FSphericalRoute Lost;
            Test.TestEqual(TEXT("Collision loss immediately blocks even a detouring query"),int32(Nav->FindRoute(
                Prior,87,1,2,Start,Goal,Lost,Pawn.Get())),int32(ESphericalNavResult::InvalidGeometry));
            Test.TestFalse(TEXT("A path pointer cannot certify the missing collision"),Nav->IsRouteCurrent(Route));
            Test.TestFalse(TEXT("A previously valid candidate cannot be admitted"),Nav->CanAcceptRoute(Route,*Pawn.Get(),Revision));
            Obstacle->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
            if (!Test.TestTrue(TEXT("Controller's unique default follower takes the spherical route"),
                Follow->RequestSphericalRoute(*Nav.Get(),*Move,Move->GetMotionKey(),Route,24).IsValid())) return Clean();
            const auto ActiveId=Follow->GetCurrentRequestId();
            Test.TestFalse(TEXT("A delayed authentic old goal cannot replace a newer accepted request"),
                Follow->RequestSphericalRoute(*Nav.Get(),*Move,Move->GetMotionKey(),Older,24).IsValid());
            Test.TestTrue(TEXT("The newer native request stays live after the late arrival"),
                          Follow->GetCurrentRequestId()==ActiveId);
            Nav->ReleaseRoute(Older);
            FSphericalRoute Replan;
            if (!Test.TestTrue(TEXT("A newer replan of the same goal can replace the prior request"),
                 Nav->FindRoute(Nav->GetBinding(),87,1,2,Start,Goal,Replan,Pawn.Get())==ESphericalNavResult::Ready &&
                 Follow->RequestSphericalRoute(*Nav.Get(),*Move,Move->GetMotionKey(),Replan,24).IsValid() &&
                 Follow->GetCurrentRequestId()!=ActiveId)) return Clean();
            Route=Replan;
            FSphericalRoute Foreign=Route;
            ++Foreign.EntityGeneration;
            Test.TestFalse(TEXT("Forged entity generation cannot replace the live request"),
                Follow->RequestSphericalRoute(*Nav.Get(),*Move,Move->GetMotionKey(),Foreign,24).IsValid());
            Test.TestEqual(TEXT("Rejected replacement leaves the real request moving"),int32(Follow->GetStatus()),
                int32(EPathFollowingStatus::Moving));
            experiment::checkpoint::FreezeProof Proof{};
            if (!Test.TestTrue(TEXT("Ordinary checkpoint freeze begins during an active route"),
                Root->GetCheckpointParticipant().FreezeForCapture(Capture,Proof)==experiment::checkpoint::StepResult::Done))
                return Clean();
            auto& NavCut=Nav->GetCheckpointParticipant();
            experiment::checkpoint::FreezeProof NavProof{};
            if (!Test.TestTrue(TEXT("Navigation closed its own mutation and query admission"),
                NavCut.FreezeForCapture(Capture,NavProof)==experiment::checkpoint::StepResult::Done)) return Clean();
            const auto Manifest=MakeManifest();
            SavedNav=NavCut.CaptureCheckpointValue(Manifest,NavProof);
            if (!Test.TestTrue(TEXT("Capture contains only active goal and committed material identities"),
                SavedNav && SavedNav->Goals.Num()==1 && SavedNav->Goals[0].Entity==87 &&
                SavedNav->Goals[0].GoalRevision==2 && SavedNav->Geometry.Num()==1 &&
                SavedNav->Geometry[0].Key.entity==33 && SavedNav->Geometry[0].Present)) return Clean();
            TArray<uint8> Bytes;
            if (!Test.TestTrue(TEXT("Versioned navigation value survives an independent binary round-trip"),
                FSphericalNavCheckpointValue::Encode(*SavedNav,Bytes) &&
                FSphericalNavCheckpointValue::Decode(Bytes)==SavedNav)) return Clean();
            Bytes.Pop();
            Test.TestFalse(TEXT("Truncated navigation data is rejected"),FSphericalNavCheckpointValue::Decode(Bytes).has_value());
            SavedSpace=Root->GetCheckpointParticipant().CaptureCheckpointValue(Manifest,Proof);
            if (!Test.TestTrue(TEXT("Capture retains the actual space identity"),SavedSpace.has_value())) return Clean();
            ResumeAt=Root->GetWorld()->GetTimeSeconds()+2.5;
            Phase=2;
        }
        else if (Phase==2)
        {
            if (ResumeAt>0)
            {
                if (Root->GetWorld()->GetTimeSeconds()<ResumeAt) return false;
                Test.TestEqual(TEXT("Freeze beyond the blocked timeout preserves the active request"),
                    int32(Follow->GetStatus()),int32(EPathFollowingStatus::Moving));
                FSphericalRoute Suspended;
                Test.TestEqual(TEXT("Frozen world rejects a new gameplay route"),int32(Nav->FindRoute(
                    Prior,87,1,8,Start,Goal,Suspended,Pawn.Get())),int32(ESphericalNavResult::Suspended));
                Nav->GetCheckpointParticipant().ReleaseFreeze(Capture);
                Root->GetCheckpointParticipant().ReleaseFreeze(Capture);
                ResumeAt=0;
                return false;
            }
            if (Follow->GetStatus()!=EPathFollowingStatus::Idle) return false;
            if (!Test.TestTrue(TEXT("Real capsule actually reached the requested world goal"),
                    Follow->HasReachedWorldGoal(*Nav.Get(),*Move,Move->GetMotionKey(),Goal,24))) return Clean();
            if (!Test.TestEqual(TEXT("A return route can start from the actual goal"),int32(Nav->FindRoute(
                Prior,87,1,3,Goal,Start,Route,Pawn.Get())),int32(ESphericalNavResult::Ready))) return Clean();
            if (!Test.TestTrue(TEXT("Return route starts a distinct request"),
                Follow->RequestSphericalRoute(*Nav.Get(),*Move,Move->GetMotionKey(),Route,24).IsValid())) return Clean();
            auto& Space=Root->GetCheckpointParticipant();
            auto& NavCut=Nav->GetCheckpointParticipant();
            const auto Manifest=MakeManifest();
            auto Missing=Manifest; Missing.entities={};
            Test.TestFalse(TEXT("Inconsistent capture entity roster fails before destructive work"),
                           NavCut.ValidateCheckpointValue(*SavedNav,Missing,Restore));
            using experiment::checkpoint::StepResult;
            Test.TestFalse(TEXT("Saved material requires a live resolver before destructive work"),
                           NavCut.ValidateCheckpointValue(*SavedNav,Manifest,Restore));
            NavCut.SetGeometryResolver([this](const experiment::material::GeometryKey& Key,FSphericalObstacleUpdate& Out)
            {
                if (Key!=experiment::material::GeometryKey{33,1,1,1} || !Obstacle.IsValid()) return StepResult::Fault;
                if (!bCollisionAvailable) { bCollisionAvailable=true; return StepResult::Deferred; }
                Out.Source=Obstacle.Get(); return StepResult::Done;
            });
            if (!Test.TestTrue(TEXT("Native navigation and sphere preflight accept the saved world"),
                NavCut.ValidateCheckpointValue(*SavedNav,Manifest,Restore) &&
                Space.ValidateCheckpointValue(*SavedSpace,Manifest,Restore))) return Clean();
            if (!Test.TestTrue(TEXT("Same-root B12 cancellation revokes the old physical binding"),
                               Space.CancelAndDrain(Restore)==StepResult::Done)) return Clean();
            Test.TestFalse(TEXT("Old route immediately loses the root binding"),Nav->IsRouteCurrent(Route));
            if (!Test.TestTrue(TEXT("Navigation participant drains old routes and native build callbacks"),
                               NavCut.CancelAndDrain(Restore)==StepResult::Done)) return Clean();
            Test.TestEqual(TEXT("Cancel invalidation closes the old controller request"),
                           int32(Follow->GetStatus()),int32(EPathFollowingStatus::Idle));
            if (!Test.TestTrue(TEXT("Both domain values install before any geometry is rebuilt"),
                Space.RestoreCheckpointValue(*SavedSpace,Manifest,Restore)==StepResult::Done &&
                NavCut.RestoreCheckpointValue(*SavedNav,Manifest,Restore)==StepResult::Done)) return Clean();
            Test.TestTrue(TEXT("Navigation waits for spatial binding"),
                          NavCut.RebuildBindings(Restore)==StepResult::Deferred);
            if (!Test.TestTrue(TEXT("Actual sphere rebuild grants the new spatial identity"),
                              Space.RebuildBindings(Restore)==StepResult::Done)) return Clean();
            const FTransform Transform=Obstacle->GetComponentTransform();
            const FVector Extent=Obstacle->GetUnscaledBoxExtent();
            Obstacle->DestroyComponent();
            auto* Fresh=NewObject<UBoxComponent>(Root.Get());
            Root->AddInstanceComponent(Fresh);
            Fresh->SetBoxExtent(Extent); Fresh->SetCollisionProfileName(TEXT("BlockAll"));
            Fresh->SetCanEverAffectNavigation(false); Fresh->SetWorldTransform(Transform); Fresh->RegisterComponent();
            Obstacle=Fresh;
            Test.TestFalse(TEXT("Saved readiness never substitutes for this generation's native mesh"),
                           NavCut.CaptureReadiness(Restore).has_value());
            Phase=3;
        }
        else if (Phase==3)
        {
            auto& NavCut=Nav->GetCheckpointParticipant();
            const auto Step=NavCut.RebuildBindings(Restore);
            if (Step==experiment::checkpoint::StepResult::Deferred) return false;
            if (!Test.TestTrue(TEXT("Rebuild waits for newly installed physical obstacle and native coverage"),
                               Step==experiment::checkpoint::StepResult::Done && bCollisionAvailable &&
                               Nav->MatchesObstacle(33,1,1,1))) return Clean();
            const auto Proof=NavCut.CaptureReadiness(Restore);
            if (!Test.TestTrue(TEXT("Fresh navigation proof identifies this exact restore and live epoch"),
                 Proof && experiment::checkpoint::MatchesReadiness(*Proof,Restore,NavCut.GetVersion(),Nav->GetBinding().Epoch)))
                 return Clean();
            Obstacle->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
            Test.TestFalse(TEXT("Losing physical pawn blocking invalidates the restored proof"),
                           NavCut.CaptureReadiness(Restore).has_value());
            Test.TestEqual(TEXT("Normal readiness also observes the lost physical collider"),
                           int32(Nav->GetBuildStatus()),int32(ESphericalNavResult::InvalidGeometry));
            Obstacle->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
            if (!Test.TestTrue(TEXT("Readiness is rechecked against the actual live collision"),
                               NavCut.CaptureReadiness(Restore).has_value())) return Clean();
            const auto* RestoredGoal=Nav->GetRestoredGoal(87);
            Test.TestTrue(TEXT("Only a logical goal is restored; physical movement waits for activation"),
                          RestoredGoal && RestoredGoal->WorldGoal==Goal && RestoredGoal->GoalRevision==2 &&
                          Follow->GetStatus()==EPathFollowingStatus::Idle);
            Root->SetMotionAdmission([](uint64 Run,uint64 Gen){return Run==7 && Gen==1;});
            FSphericalRoute NewRoute;
            Test.TestEqual(TEXT("Re-query in the rebuilt domain uses the restored obstacle"),int32(Nav->FindRoute(
                Nav->GetBinding(),87,1,4,Start,Goal,NewRoute,Pawn.Get())),int32(ESphericalNavResult::Ready));
            auto* OldRoot=Root->GetWorld()->SpawnActor<ASphericalWorldRoot>(FVector(480000,10000,250000),FRotator::ZeroRotator);
            auto* SpatialConfig=LoadObject<USphericalWorldConfig>(nullptr,*Root->GetBoundConfigPath());
            auto* NavConfig=LoadObject<USphericalNavigationConfig>(nullptr,*SavedNav->ConfigPath);
            if (!OldRoot || !SpatialConfig || !NavConfig || !OldRoot->InitializeSpatial(SpatialConfig))
            { if (OldRoot) OldRoot->Destroy(); return Fail(TEXT("Could not create the stale physical root")); }
            OldRoot->BindCheckpointRun(7,0);
            const auto Current=Nav->GetBinding();
            Test.TestFalse(TEXT("A late prepare from the still-live generation-zero root cannot revoke generation one"),
                           Nav->PrepareNavigation(7,0,*OldRoot,*NavConfig));
            Test.TestTrue(TEXT("Rejected old root preserves new epoch and its real route"),
                          Nav->GetBinding()==Current && Nav->IsRouteCurrent(NewRoute));
            OldRoot->Destroy();
            FSphericalRoute Stale;
            Test.TestEqual(TEXT("Late request from old generation rejected"),int32(Nav->FindRoute(Prior,87,1,4,Goal,Start,Stale)),
                           int32(ESphericalNavResult::InvalidBinding));
            Test.TestTrue(TEXT("Rebuild establishes a distinct epoch and recovery generation"),
                          Nav->GetBinding().Epoch!=Prior.Epoch && Nav->GetBinding().WorldGeneration==1);
            RemovedBounds=Obstacle->Bounds.GetBox();
            Obstacle->DestroyComponent();
            ResumeAt=FPlatformTime::Seconds()+0.5;
            Phase=4;
        }
        else if (Phase==4)
        {
            if (FPlatformTime::Seconds()<ResumeAt) return false;
            Test.TestEqual(TEXT("Multiple ticks without a transaction never retire the missing collider"),
                int32(Nav->GetBuildStatus()),int32(ESphericalNavResult::InvalidGeometry));
            auto Next=Capture;
            Next.recoveryGeneration=1;
            ++Next.captureId;
            ++Next.freezeToken;
            experiment::checkpoint::FreezeProof Proof{};
            auto& NavCut=Nav->GetCheckpointParticipant();
            Test.TestTrue(TEXT("A missing committed collider prevents another capture"),
                NavCut.FreezeForCapture(Next,Proof)==experiment::checkpoint::StepResult::Fault);
            NavCut.ReleaseFreeze(Next);
            const auto Binding=Nav->GetBinding();
            const experiment::material::BoundsCm Bounds{{RemovedBounds.Min.X,RemovedBounds.Min.Y,RemovedBounds.Min.Z},
                {RemovedBounds.Max.X,RemovedBounds.Max.Y,RemovedBounds.Max.Z}};
            const experiment::material::GeometryChange Remove{experiment::material::GeometryKey{33,1,1,1},std::nullopt,Bounds,std::nullopt};
            const experiment::material::TransactionKey Transaction{{Binding.Run,Binding.WorldGeneration,2,1,1,1,1,0,0.01},2};
            FSphericalMaterialNavigationObserver Receiver(*Nav.Get(),Binding,
                [](const experiment::material::GeometryKey&,FSphericalObstacleUpdate&){return false;});
            Receiver.GeometryCommitted(Transaction,{&Remove,1});
            if (!Test.TestTrue(TEXT("Exact committed removal can still retire a destroyed component"),Receiver.WasApplied())) return Clean();
            Receiver.GeometryCommitted(Transaction,{&Remove,1});
            Test.TestFalse(TEXT("Duplicate removal does not grant a second retirement"),Receiver.WasApplied());
            Phase=5;
        }
        else if (Phase==5)
        {
            if (Nav->GetBuildStatus()!=ESphericalNavResult::Ready) return false;
            FSphericalRoute Reopened;
            Test.TestEqual(TEXT("Rebuilt area is usable after the real retirement"),int32(Nav->FindRoute(
                Nav->GetBinding(),87,1,5,Start,Goal,Reopened,Pawn.Get())),int32(ESphericalNavResult::Ready));
            return Clean();
        }
        return false;
    }
private:
    experiment::checkpoint::CheckpointManifest MakeManifest()
    {
        Versions[0]=Root->GetCheckpointParticipant().GetVersion();
        Versions[1]=Nav->GetCheckpointParticipant().GetVersion();
        return {Capture,Root->GetSpatialRevision(),Versions,Entities};
    }
    bool Fail(const FString& Message) { Test.AddError(Message); return Clean(); }
    bool Clean()
    {
        if (Nav.IsValid())
        {
            Nav->GetCheckpointParticipant().SetGeometryResolver({});
            Nav->CancelAndDrain();
        }
        if (Controller.IsValid()) Controller->Destroy();
        if (Pawn.IsValid()) Pawn->Destroy();
        if (Root.IsValid()) Root->Destroy();
        return true;
    }
    FAutomationTestBase& Test;
    TSharedRef<FNavRouteTestWorld> Fixture;
    TWeakObjectPtr<ASphericalWorldRoot> Root;
    TWeakObjectPtr<USphericalNavigationComponent> Nav;
    TWeakObjectPtr<AMovementProbeCharacter> Pawn;
    TWeakObjectPtr<ANavProbeController> Controller;
    TWeakObjectPtr<UBoxComponent> Obstacle;
    FVector Start,Goal;
    double Deadline;
    int32 Phase{};
    FBox RemovedBounds{ForceInit};
    double ResumeAt{};
    experiment::checkpoint::CaptureBarrier Capture{7,0,41,42,43,0.0};
    std::array<experiment::checkpoint::DomainVersion,2> Versions{};
    std::array<experiment::checkpoint::EntityVersion,2> Entities{{
        {33,1,experiment::checkpoint::EntityState::Present,false},{87,1,experiment::checkpoint::EntityState::Present,false}}};
    experiment::checkpoint::RestoreKey Restore{7,41,51,1,61};
    std::optional<FSphericalCheckpointValue> SavedSpace;
    std::optional<FSphericalNavCheckpointValue> SavedNav;
    bool bCollisionAvailable{};
    FSphericalNavBinding Prior;
    FSphericalRoute Route;
};
}

bool FNavRouteChecks::RunTest(const FString&)
{
    const auto Fixture=MakeShared<FNavRouteTestWorld>();
    if (!TestTrue(TEXT("Dedicated game world with its own physics, AI and navigation"),Fixture->Start())) return false;
    UWorld* World=Fixture->World;
    for (const auto& C:GEngine->GetWorldContexts())
    {
        if (!C.World() || C.World()==World || C.WorldType!=EWorldType::Game) continue;
        if (!TestTrue(TEXT("Fixture cannot take over another world's navigation system"),
            C.World()->GetNavigationSystem()!=World->GetNavigationSystem())) return false;
    }
    auto* Spatial=LoadObject<USphericalWorldConfig>(nullptr,TEXT("/Game/UEgame/World/Spherical/DA_SphericalWorld.DA_SphericalWorld"));
    auto* NavConfig=LoadObject<USphericalNavigationConfig>(nullptr,TEXT("/Game/UEgame/World/Navigation/DA_SphericalNavigation.DA_SphericalNavigation"));
    if (!TestNotNull(TEXT("Authored navigation config"),NavConfig)) return false;
    const FRotator Tilt(42,15,0);
    auto* Root=World->SpawnActor<ASphericalWorldRoot>(FVector(210000,180000,150000),Tilt);
    if (!Root || !Spatial || !Root->InitializeSpatial(Spatial)) { if(Root) Root->Destroy(); AddError(TEXT("Test cap failed")); return false; }
    Root->BindCheckpointRun(7,0);
    auto* Nav=NewObject<USphericalNavigationComponent>(Root);
    Root->AddInstanceComponent(Nav); Nav->RegisterComponent();
    if (!Nav->PrepareNavigation(7,0,*Root,*NavConfig))
    { Root->Destroy(); AddError(TEXT("Could not prepare navigation on the real cap")); return false; }
    const auto& F=*Root->GetResolvedFrame();
    const experiment::NavChartDomain Chart{F,0.9,-25,30};
    auto At=[&](double X,double Y,double H) {
        return FSphericalDataMapper::Centimeters(*experiment::NavChartMath::NavToWorld(Chart,{X,Y,H})); };
    const auto Start=At(-7,15,0), Goal=At(7,15,0);
    auto* Pawn=World->SpawnActor<AMovementProbeCharacter>(At(-7,15,1.1),Tilt);
    auto* Controller=World->SpawnActor<ANavProbeController>();
    if (!Pawn || !Controller) { if(Pawn) Pawn->Destroy(); if(Controller) Controller->Destroy(); Root->Destroy(); return false; }
    Controller->Possess(Pawn);
    auto* Move=CastChecked<USphericalCharacterMovementComponent>(Pawn->GetCharacterMovement());
    const FSphericalMotionKey Key{7,87,1,Root->GetSpatialRevision(),0};
    if (!Move->BindMotionContext(Key,*Root) || !Move->SetAutonomousMovementAllowed(Key,true) ||
        !Move->SetLocomotionGait(Key,ESphericalGait::Jog))
    { Controller->Destroy(); Pawn->Destroy(); Root->Destroy(); AddError(TEXT("Could not bind the actual movement component")); return false; }
    auto* Box=NewObject<UBoxComponent>(Root);
    Root->AddInstanceComponent(Box);
    Box->SetBoxExtent(FVector(75,230,110));
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->SetCanEverAffectNavigation(false);
    Box->SetWorldLocationAndRotation(At(0,15,0.85),Tilt);
    Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Box->RegisterComponent();
    ADD_LATENT_AUTOMATION_COMMAND(FExerciseRoute(*this,Fixture,*Root,*Nav,*Pawn,*Controller,*Box,Start,Goal));
    return true;
}
#endif
