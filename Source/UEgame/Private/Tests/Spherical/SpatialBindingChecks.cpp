#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalDataMapper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSphericalWorldBinding, "UEgame.B03.World.SpatialBinding",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSphericalWorldBinding::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) { World = Context.World(); break; }
    if (!TestNotNull(TEXT("Running game world"), World)) return false;
    auto* Config = LoadObject<USphericalWorldConfig>(nullptr,
        TEXT("/Game/UEgame/World/Spherical/DA_SphericalWorld.DA_SphericalWorld"));
    if (!TestNotNull(TEXT("Cookable spherical configuration"), Config)) return false;
    const FTransform Transform(FRotator(7,23,5), FVector(250000,180000,70000));
    auto* Root = World->SpawnActor<ASphericalWorldRoot>(Transform.GetLocation(),Transform.Rotator());
    if (!TestNotNull(TEXT("World root"), Root)) return false;
    ON_SCOPE_EXIT { Root->Destroy(); };
    TestFalse(TEXT("Missing configuration cannot publish space"), Root->InitializeSpatial(nullptr));
    auto* Broken = DuplicateObject<USphericalWorldConfig>(Config, Root);
    Broken->PrimeMeridianLocal = Broken->NorthAxisLocal;
    TestFalse(TEXT("Invalid global axes cannot publish space"), Root->InitializeSpatial(Broken));
    if (!TestTrue(TEXT("Authored asset installed in physics"), Root->InitializeSpatial(Config))) return false;
    TestTrue(TEXT("Same configuration is idempotent"), Root->InitializeSpatial(Config));
    TestFalse(TEXT("Foreign config cannot reuse old readiness"), Root->InitializeSpatial(Broken));
    const auto* Frame = Root->GetResolvedFrame();
    const auto* Layout = Root->GetPublicMapLayout();
    if (!TestNotNull(TEXT("Effective frame"), Frame) || !TestNotNull(TEXT("Public layout"), Layout)) return false;
    TestTrue(TEXT("Spatial identity"), Root->GetSpatialRevision() == static_cast<uint64>(Config->SpatialRevision));
    TestTrue(TEXT("Center incorporates root translation and rotation exactly once"),
        FSphericalDataMapper::Centimeters(Frame->centerMeters).Equals(Transform.TransformPosition(Config->CenterLocalMeters*100),0.01));
    TestTrue(TEXT("Independent north axis"), FSphericalDataMapper::ToVector(Frame->northAxis).Equals(
        Transform.TransformVectorNoScale(Config->NorthAxisLocal),1e-8));
    auto SurfaceHit = [&](double X, double Y, FHitResult& Hit) {
        return World->LineTraceSingleByChannel(Hit,Transform.TransformPosition(FVector(X,Y,3000)),
            Transform.TransformPosition(FVector(X,Y,-3000)),ECC_Visibility);
    };
    for (const auto Point : {FVector2D(0,0),FVector2D(2400,1600),FVector2D(-3200,-2000)})
    {
        FHitResult Hit;
        if (!TestTrue(TEXT("Actual ground triangles block traces"), SurfaceHit(Point.X,Point.Y,Hit))) return false;
        TestTrue(TEXT("Trace struck local cap"), Hit.GetComponent() == Root->GetSurface());
        auto Projected = experiment::SphericalMath::TryProject(*Frame,FSphericalDataMapper::Meters(Hit.ImpactPoint),{});
        TestTrue(TEXT("Collision vertex lies on same metre reference sphere"), Projected && FMath::Abs(Projected->heightMeters)<0.02);
    }
    FHitResult Outside;
    TestFalse(TEXT("No ground or wall outside bounded activity area"), SurfaceHit(10000,0,Outside));
    TArray<const UBoxComponent*> Walls;
    Root->GetAirWalls(Walls);
    TestEqual(TEXT("Connected rectangular boundary"), Walls.Num(),4);
    for (const FVector Side : {FVector(7000,0,0),FVector(-7000,0,0),FVector(0,5000,0),FVector(0,-5000,0)})
    {
        FHitResult Hit;
        const FVector Start = Transform.TransformPosition(FVector(0,0,250));
        const FVector End = Transform.TransformPosition(Side + FVector(0,0,250));
        const bool bBlocked = World->SweepSingleByChannel(Hit,Start,End,Transform.GetRotation(),ECC_Pawn,
            FCollisionShape::MakeCapsule(40,90));
        TestTrue(TEXT("Invisible boundary blocks capsule"), bBlocked && Walls.Contains(Cast<UBoxComponent>(Hit.GetComponent())));
    }
    TestTrue(TEXT("Both regions use outlines"), Layout->TownOutline.Num()>=3 && Layout->ForestOutline.Num()>=3);
    for (auto Anchor : {Layout->TownGate,Layout->RoadMarker})
    {
        auto Projection = experiment::SphericalMath::TryProject(*Frame,FSphericalDataMapper::Meters(Anchor),{});
        TestTrue(TEXT("Map anchors share the ground reference"), Projection && FMath::Abs(Projection->heightMeters)<1e-6);
    }
    using namespace experiment::checkpoint;
    Root->BindCheckpointRun(7,0);
    auto& Domain=Root->GetCheckpointParticipant();
    const CaptureBarrier Cut{7,0,5,8,3,17.0};
    const DomainVersion Version=Domain.GetVersion();
    const CheckpointManifest Manifest{Cut,Root->GetSpatialRevision(),{&Version,1},{}};
    FreezeProof Proof{};
    if (!TestTrue(TEXT("Stable spatial capture"),Domain.FreezeForCapture(Cut,Proof)==StepResult::Done)) return false;
    auto Value=Domain.CaptureCheckpointValue(Manifest,Proof);
    if (!TestTrue(TEXT("Spatial value references the live cap"),Value.has_value())) return false;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Encode immutable spatial value"),FSphericalCheckpointValue::Encode(*Value,Bytes))) return false;
    const auto Decoded=FSphericalCheckpointValue::Decode(Bytes);
    if (!TestTrue(TEXT("Decoded spatial reference matches world"),Decoded &&
        Decoded->ConfigPath==Value->ConfigPath && Decoded->Frame==Value->Frame && Decoded->SpatialRevision==Value->SpatialRevision)) return false;
    Bytes.Pop();
    TestFalse(TEXT("Truncated spatial value rejected"),FSphericalCheckpointValue::Decode(Bytes).has_value());
    Domain.ReleaseFreeze(Cut);
    TestFalse(TEXT("Released capture proof is stale"),Domain.CaptureCheckpointValue(Manifest,Proof).has_value());
    const RestoreKey Target{7,5,9,1,3};
    TestTrue(TEXT("Valid spatial preflight"),Domain.ValidateCheckpointValue(*Value,Manifest,Target));
    auto BrokenValue=*Value;
    ++BrokenValue.SpatialRevision;
    TestFalse(TEXT("Spatial revision mismatch rejected"),Domain.ValidateCheckpointValue(BrokenValue,Manifest,Target));
    TestTrue(TEXT("Install and rebuild the same spatial revision after revocation"),
        Domain.CancelAndDrain(Target)==StepResult::Done &&
        Domain.RestoreCheckpointValue(*Value,Manifest,Target)==StepResult::Done &&
        Domain.RebuildBindings(Target)==StepResult::Done);
    const auto Ready=Domain.CaptureReadiness(Target);
    TestTrue(TEXT("Ready comes from registered live collision"),Ready && MatchesReadiness(*Ready,Target,Version,Ready->rebuildSerial));
    for (auto* Blocker : {static_cast<UPrimitiveComponent*>(Root->FindComponentByClass<UStaticMeshComponent>()),
                          static_cast<UPrimitiveComponent*>(Root->FindComponentByClass<UBoxComponent>())})
    {
        Blocker->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
        TestNull(TEXT("Overlap cannot replace authoritative blocking geometry"),Root->GetResolvedFrame());
        TestFalse(TEXT("Lost blocking rejects old recovery readiness"),Domain.CaptureReadiness(Target).has_value());
        Blocker->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
        TestTrue(TEXT("Restored live blocking requalifies the space"),Domain.CaptureReadiness(Target).has_value());
    }
    TestTrue(TEXT("Old generation cannot freeze again"),Domain.FreezeForCapture(Cut,Proof)==StepResult::Fault);
    return true;
}
#endif
