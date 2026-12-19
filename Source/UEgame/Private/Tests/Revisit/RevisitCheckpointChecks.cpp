#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/Revisit/RevisitTestPlayer.h"
#include "Revisit/RevisitCheckpointParticipant.h"
#include "Revisit/RevisitConfig.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Navigation/SphericalNavCheckpointParticipant.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevisitCheckpointChecks,"UEgame.B10.World.LayoutCheckpoint",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

bool FRevisitCheckpointChecks::RunTest(const FString&)
{
    using namespace experiment::checkpoint;
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    if (!TestNotNull(TEXT("Game world"),World)) return false;
    RevisitTest::RestoreLocalWindow(*World);
    auto* Root = World->SpawnActor<ASphericalWorldRoot>(FVector(110000,135000,163000),FRotator(32,14,7));
    if (!TestNotNull(TEXT("Isolated rotated terrain"),Root)) return false;
    ON_SCOPE_EXIT { Root->Destroy(); };
    auto* Space = LoadObject<USphericalWorldConfig>(nullptr,
        TEXT("/Game/UEgame/World/Spherical/DA_SphericalWorld.DA_SphericalWorld"));
    if (!TestTrue(TEXT("Real terrain mesh"),Root->InitializeSpatial(Space))) return false;
    Root->BindCheckpointRun(19,4);
    auto* Config = NewObject<URevisitConfig>(Root);
    auto* Layout = NewObject<URevisitLayoutComponent>(Root);
    auto* Narrative = NewObject<URevisitNarrativeComponent>(Root);
    auto* Presenter = NewObject<URevisitPresentationComponent>(Root);
    Layout->RegisterComponent();
    Narrative->RegisterComponent();
    Presenter->RegisterComponent();
    ON_SCOPE_EXIT { Layout->ResetLayout(); };
    const FRevisitLayoutJob Job{19,17,2,4,6,13,71,72,experiment::RescueMethod::Magic};
    auto& Revisit = Narrative->GetCheckpointParticipant();
    auto& Terrain = Root->GetCheckpointParticipant();
    if (!TestTrue(TEXT("Prepare authored route"),Config->ImportSource(true) &&
        Revisit.Configure(19,4,*Root,*Config,*Layout,*Presenter) && Layout->PrepareLayout(Job,*Root,*Config)))
        return false;
    const auto* Prepared = Layout->CapturePreparedLayout();
    if (!TestNotNull(TEXT("Layout is live"),Prepared)) return false;
    const auto Gate = Prepared->PlayerFeet;
    const auto Previous = Prepared->TeacherActor;
    const FVector At = Previous->GetActorLocation();
    const FVector Axis = Previous->GetActorForwardVector();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RevisitFirstContact),false);
    FHitResult Hit;
    TestTrue(TEXT("Story identity and actual first contact, no damage receiver"),
        Prepared->Teacher.StoryPerson == 13 && Prepared->Teacher.Entity == 71 && !Previous->CanBeDamaged() &&
        World->SweepSingleByChannel(Hit,At+Axis*120.,At-Axis*120.,FQuat::Identity,ECC_Visibility,
            FCollisionShape::MakeSphere(10.f),Query) && Hit.GetActor() == Previous.Get() &&
        Hit.GetComponent() == Previous->ContactProxy());
    FCheckpointWorldInventory Out;
    Out.SpatialRevision = Root->GetSpatialRevision();
    Out.Domains.Add(Terrain.GetVersion());
    TestTrue(TEXT("No revisit roster in rescue"),Revisit.AppendInventory(experiment::ExperimentPhase::Rescue,nullptr,Out)
        && Out.Domains.Num()==1 && Out.Entities.IsEmpty());
    TestFalse(TEXT("A live town without navigation cannot be saved as Revisit"),
        Revisit.AppendInventory(experiment::ExperimentPhase::Revisit,nullptr,Out));
    if (!TestTrue(TEXT("TimeSkip permits a prepared layout pending its navigation build"),
        Revisit.AppendInventory(experiment::ExperimentPhase::TimeSkip,nullptr,Out) &&
        Out.Domains.Num()==2 && Out.Entities.Num()==2)) return false;
    const CaptureBarrier Barrier{19,4,101,102,103,10.};
    const CheckpointManifest M{Barrier,Out.SpatialRevision,{Out.Domains.GetData(),2},{Out.Entities.GetData(),2}};
    FreezeProof TerrainProof, StoryProof;
    if (!TestTrue(TEXT("Shared freeze"),Terrain.FreezeForCapture(Barrier,TerrainProof)==StepResult::Done &&
        Revisit.FreezeForCapture(Barrier,StoryProof)==StepResult::Done)) return false;
    const auto SpaceValue = Terrain.CaptureCheckpointValue(M,TerrainProof);
    const auto Story = Revisit.CaptureCheckpointValue(M,StoryProof);
    Revisit.ReleaseFreeze(Barrier);
    Terrain.ReleaseFreeze(Barrier);
    if (!TestTrue(TEXT("Captured layout and terrain"),SpaceValue && Story && Story->Layout == Job)) return false;
    TArray<uint8> Bytes;
    TestTrue(TEXT("Typed layout roundtrip"),FRevisitCheckpointValue::Encode(*Story,Bytes) &&
        FRevisitCheckpointValue::Decode(Bytes) == Story);
    FCheckpointEnvelope Saved;
    Saved.SpatialRevision = Out.SpatialRevision;
    Saved.Session.state.phase = experiment::ExperimentPhase::Revisit;
    Saved.Session.state.rescueResult.emplace();
    Saved.Session.state.rescueResult->succeeded = true;
    Saved.Session.state.rescueResult->method = Job.Branch;
    Saved.Domains.Add(FCheckpointDomainSection{Revisit.GetVersion(),Bytes});
    const auto CanRead = [&] {
        FCheckpointWorldInventory Inventory;
        return Revisit.AppendInventory(experiment::ExperimentPhase::Revisit,&Saved,Inventory);
    };
    TestFalse(TEXT("Absent navigation section rejects town"),CanRead());
    FSphericalNavCheckpointValue Map{TEXT("/Game/UEgame/World/Navigation/DA_SphericalNavigation.DA_SphericalNavigation"),
        1,Out.SpatialRevision};
    Saved.Domains.Add(FCheckpointDomainSection{{Domain::Navigation,1,1,1},{}});
    const auto WriteMap = [&] { return FSphericalNavCheckpointValue::Encode(Map,Saved.Domains.Last().Data); };
    Map.Geometry.Add(FSphericalNavObstacleValue{{71,6,6,6},true});
    TestTrue(TEXT("Missing crowd obstacle rejects town"),WriteMap() && !CanRead());
    Map.Geometry.Add(FSphericalNavObstacleValue{{72,6,6,6},true});
    TestTrue(TEXT("Both complete live keys allow preflight"),WriteMap() && CanRead());
    Map.Geometry[1].Present = false;
    TestTrue(TEXT("A retired crowd proxy is not a live obstacle"),WriteMap() && !CanRead());
    Map.Geometry[1].Present = true;
    --Map.Geometry[0].Key.poseRevision;
    TestTrue(TEXT("Stale teacher pose rejects town"),WriteMap() && !CanRead());
    Bytes.Add(0);
    TestFalse(TEXT("Reject trailing fields"),FRevisitCheckpointValue::Decode(Bytes).has_value());
    const RestoreKey Key{19,101,111,5,113};
    auto Forged = *Story;
    Forged.Layout.TeacherEntity = 73;
    TestFalse(TEXT("Reject missing teacher ledger"),Revisit.ValidateCheckpointValue(Forged,M,Key));
    Forged = *Story;
    ++Forged.Content;
    TestFalse(TEXT("Reject foreign content"),Revisit.ValidateCheckpointValue(Forged,M,Key));
    // A valid saved encounter was interrupted while both speakers were in range.
    auto Interacting = *Story;
    Interacting.NextGeneration = 18;
    Interacting.Approach = 3;
    Interacting.Met = Interacting.NearCrowd = 1;
    Interacting.RetryRemaining = 4.25;
    Interacting.InterruptedSlot = uint8(experiment::RevisitSlot::Teacher)+1;
    if (!TestTrue(TEXT("Preflight and retirement"),Revisit.ValidateCheckpointValue(Interacting,M,Key) &&
        Terrain.CancelAndDrain(Key)==StepResult::Done && Revisit.CancelAndDrain(Key)==StepResult::Done &&
        !Previous.IsValid() && !Layout->CapturePreparedLayout() &&
        Revisit.ValidateCheckpointValue(Interacting,M,Key))) return false;
    auto* Local = World->GetFirstPlayerController();
    auto* Player = Local ? Cast<AExperimentCharacter>(Local->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Real player for the gate occupancy regression"),Player)) return false;
    const FTransform Original = Player->GetActorTransform();
    ON_SCOPE_EXIT { Player->SetActorTransform(Original,false,nullptr,ETeleportType::TeleportPhysics); };
    const FVector Position = Gate.GetLocation()+Gate.GetUnitAxis(EAxis::Z)*
        (Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.);
    if (!TestTrue(TEXT("Possessed pawn already occupies its own arrival point"),
        Player->SetActorLocationAndRotation(Position,Gate.GetRotation(),false,nullptr,ETeleportType::TeleportPhysics) &&
        Player->GetCapsuleComponent()->IsQueryCollisionEnabled() &&
        Player->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block)) return false;
    if (!TestTrue(TEXT("Wait for real terrain and restore around the existing pawn"),
        Terrain.RestoreCheckpointValue(*SpaceValue,M,Key)==StepResult::Done &&
        Revisit.RestoreCheckpointValue(Interacting,M,Key)==StepResult::Done &&
        Revisit.RebuildBindings(Key)==StepResult::Deferred &&
        Terrain.RebuildBindings(Key)==StepResult::Done && Revisit.RebuildBindings(Key)==StepResult::Done &&
        Revisit.RebuildBindings(Key)==StepResult::Done)) return false;
    const auto* Fresh = Layout->CapturePreparedLayout();
    if (!TestTrue(TEXT("Fresh generation and live placement"),Fresh && Fresh->Job.Recovery == 5 &&
        Fresh->TeacherActor->GetActorLocation().Equals(At,.1) && Fresh->TeacherActor != Previous &&
        !Narrative->CurrentSegment() && Revisit.CaptureReadiness(Key).has_value())) return false;
    const CaptureBarrier ContinueBarrier{19,5,111,114,103,10.};
    const CheckpointManifest Continuation{ContinueBarrier,M.spatialRevision,M.versions,M.entities};
    if (!TestTrue(TEXT("New generation continuation before narrative activation"),
        Terrain.FreezeForCapture(ContinueBarrier,TerrainProof)==StepResult::Done &&
        Revisit.FreezeForCapture(ContinueBarrier,StoryProof)==StepResult::Done)) return false;
    const auto Retained = Revisit.CaptureCheckpointValue(Continuation,StoryProof);
    Revisit.ReleaseFreeze(ContinueBarrier);
    Terrain.ReleaseFreeze(ContinueBarrier);
    Interacting.Layout.Recovery = Key.recoveryGeneration;
    Interacting.Capture = ContinueBarrier.captureId;
    TestTrue(TEXT("Continuation keeps cursor, cooldown and interrupted slot but rewrites the generation"),
        Retained && *Retained == Interacting && !Narrative->CurrentSegment());
    Fresh->CrowdActor->SetActorEnableCollision(false);
    TestFalse(TEXT("Lost live collision revokes readiness"),Revisit.CaptureReadiness(Key).has_value());
    return true;
}
#endif
