#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "World/Navigation/SphericalNavGeometryComponent.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Spherical/SphericalWorldRoot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNavGeometryChecks,"UEgame.B04.Navigation.GeometryExport",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

bool FNavGeometryChecks::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType==EWorldType::Game) World=Context.World();
    if (!TestNotNull(TEXT("Game world"),World)) return false;
    ASphericalWorldRoot* Root = nullptr;
    for (TActorIterator<ASphericalWorldRoot> It(World); It; ++It)
        if (It->GetResolvedFrame()) { Root=*It; break; }
    if (!TestNotNull(TEXT("Prepared spatial root"),Root)) return false;
    const experiment::NavChartDomain Domain{*Root->GetResolvedFrame(),0.9,-25,30};
    const auto* Surface = Root->GetSurface();
    auto Geometry = FSphericalNavGeometry::FromCollision(*Surface,Domain,2);
    if (!TestTrue(TEXT("Actual surface collision exported"),Geometry.IsValid())) return false;
    TestTrue(TEXT("Finite local cap triangles"),Geometry->Indices.Num()>=3 && Geometry->Bounds.IsValid);
    const FVector Size = Geometry->Bounds.GetSize();
    TestTrue(TEXT("Curved ground unfolds into a wide low layer"),Size.X>11000 && Size.Y>7400 && Size.Z<12);
    for (const auto& V : Geometry->Vertices)
        if (!Geometry->Bounds.IsInsideOrOn(V)) { AddError(TEXT("An exported triangle is outside its navigation bounds")); return false; }
    TArray<const UBoxComponent*> Walls;
    Root->GetAirWalls(Walls);
    if (!TestEqual(TEXT("Four collision boundaries"),Walls.Num(),4)) return false;
    for (const auto* Wall : Walls)
    {
        auto Snapshot = FSphericalNavGeometry::FromCollision(*Wall,Domain,2);
        TestTrue(TEXT("Each physical boundary produces its own curved navigation mesh"),
                 Snapshot && Snapshot->Indices.Num()>36 && Snapshot->Bounds.GetSize().Z>500);
    }
    const TArray<FVector> Invalid{FSphericalDataMapper::Centimeters(Domain.frame.centerMeters)};
    const TArray<int32> Indices{0,0,0};
    TestFalse(TEXT("A corrupt source cannot be partially exported"),FSphericalNavGeometry::FromTriangles(Invalid,Indices,Domain,2).IsValid());
    auto* Probe=NewObject<UBoxComponent>(Root);
    Probe->SetBoxExtent(FVector(30));
    Probe->SetWorldLocation(Surface->GetComponentLocation());
    Probe->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Probe->SetCanEverAffectNavigation(false);
    Probe->RegisterComponent();
    for (const auto Response:{ECR_Overlap,ECR_Ignore,ECR_Block})
    {
        Probe->SetCollisionResponseToChannel(ECC_Pawn,Response);
        TestEqual(TEXT("Navigation exports only sources blocking the real pawn channel"),
            FSphericalNavGeometry::FromCollision(*Probe,Domain,2).IsValid(),Response==ECR_Block);
    }
    Probe->DestroyComponent();
    // All three edge midpoints and the centroid have error below 2 cm on this
    // narrow face; the unrefined AB edge exceeds 2 cm at t=0.45.
    const experiment::NavChartDomain EdgeChart{{{},100,{1,0,0},{0,1,0},{0,0,1},{0,1,0},{1,0,0}},0.8,-25,30};
    const TArray<FVector> Thin{{0,0,8000},{23.9,0,12000},{0,0.1,8000}};
    const TArray<int32> Triangle{0,1,2};
    const auto Refined=FSphericalNavGeometry::FromTriangles(Thin,Triangle,EdgeChart,2);
    if (!TestTrue(TEXT("Whole-face error bound subdivides the narrow sloping face"),
        Refined && Refined->Indices.Num()>3)) return false;
    const FVector Sample=FMath::Lerp(Thin[0],Thin[1],0.45);
    double Lower=-1,Upper=2;
    FVector LowerNav,UpperNav;
    for (const auto& V:Refined->Vertices)
    {
        if (FMath::Abs(V.Y)>1e-9) continue;
        const auto W=experiment::NavChartMath::NavToWorld(EdgeChart,FSphericalDataMapper::Meters(V));
        if (!W) return false;
        const double T=(W->z*100-8000)/4000;
        if (T<=0.45 && T>Lower) { Lower=T; LowerNav=V; }
        if (T>0.45 && T<Upper) { Upper=T; UpperNav=V; }
    }
    const auto Exact=experiment::NavChartMath::WorldToNav(EdgeChart,FSphericalDataMapper::Meters(Sample));
    TestTrue(TEXT("Interpolated point at 45 percent respects the specified error"),
        Exact && Lower>=0 && Upper<=1.000001 && FVector::Dist(FSphericalDataMapper::Centimeters(*Exact),
            FMath::Lerp(LowerNav,UpperNav,(0.45-Lower)/(Upper-Lower)))<=2);
    return true;
}
#endif
