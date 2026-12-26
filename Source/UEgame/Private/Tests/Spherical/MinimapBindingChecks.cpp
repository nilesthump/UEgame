#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TextureResource.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Components/SceneComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "World/Spherical/MapPresentationTrace.h"
#include "World/Spherical/SphericalMinimapRig.h"
#include "World/Spherical/SphericalMinimapComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSphericalMinimapBinding,"UEgame.B03.World.MinimapBinding",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

bool FSphericalMinimapBinding::RunTest(const FString&)
{
    UWorld* World=nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType==EWorldType::Game) World=Context.World();
    auto* PC=World ? World->GetFirstPlayerController() : nullptr;
    if (!TestNotNull(TEXT("Running local controller"),PC)) return false;
    auto* Map=PC->FindComponentByClass<USphericalMinimapComponent>();
    if (!TestNotNull(TEXT("Minimap from the normal game setup"),Map)) return false;
    if (!TestNotNull(TEXT("Normal game starts with a possessed pawn"),PC->GetPawn().Get())) return false;
    // Inspect the stationary startup image before any refresh, camera input or rebind.
    auto* Startup=Map->GetDisplayedTarget();
    if (!TestNotNull(TEXT("Normal game pawn is already displayed"),Startup)) return false;
    TArray<FColor> Pixels;
    auto Read=[&](UTextureRenderTarget2D* Target)
    {
        auto* Resource=Target->GameThread_GetRenderTargetResource();
        return Resource && Resource->ReadPixels(Pixels) && Pixels.Num()==Target->SizeX*Target->SizeY;
    };
    const auto CountColor=[&](auto Pred)
    {
        int32 Count=0;
        for (const auto Color : Pixels) if (Pred(Color)) ++Count;
        return Count;
    };
    if (!TestTrue(TEXT("Read the untouched map before first control input"),Read(Startup))) return false;
    const auto TownPixels=[&](){return CountColor([](FColor C){return C.R>90 && C.R>1.35*C.G && C.G>1.25*C.B;});};
    const auto ForestPixels=[&](){return CountColor([](FColor C){return C.G>75 && C.G>1.3*C.R && C.G>1.2*C.B;});};
    const int32 Town=TownPixels(), Forest=ForestPixels();
    AddInfo(FString::Printf(TEXT("Startup map colors town=%d forest=%d"),Town,Forest));
    TestTrue(TEXT("Stationary startup map contains both region colors"),Town>8 && Forest>8);
    ASphericalWorldRoot* Root=nullptr;
    for (TActorIterator<ASphericalWorldRoot> It(World);It;++It)
        if (It->GetResolvedFrame() && It->GetOwner()) Root=*It;
    if (!TestNotNull(TEXT("Prepared space"),Root)) return false;
    auto* StartPawn=PC->GetPawn().Get();
    auto* Body=Cast<UPrimitiveComponent>(StartPawn->GetRootComponent());
    if (!TestNotNull(TEXT("Spawned pawn has physical bounds"),Body)) return false;
    const FVector Center=StartPawn->GetActorLocation();
    const FVector Up=(Center-FSphericalDataMapper::Centimeters(Root->GetResolvedFrame()->centerMeters)).GetSafeNormal();
    FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(B03SpawnClearance),false,StartPawn);
    FHitResult Ground;
    if (!TestTrue(TEXT("Starting pawn is over the actual active cap"),World->LineTraceSingleByChannel(
        Ground,Center+Up*100,Center-Up*250,ECC_Visibility,GroundQuery) && Ground.GetComponent()==Root->GetSurface())) return false;
    const double HalfHeight=Body->CalcBounds(FTransform::Identity).BoxExtent.Z;
    AddInfo(FString::Printf(TEXT("Pawn center %s, ground clearance %.2f cm, collision half-height %.2f cm"),
        *Center.ToCompactString(),(Center-Ground.ImpactPoint)|Up,HalfHeight));
    TestTrue(TEXT("Initial collision is clear of the ground"),((Center-Ground.ImpactPoint)|Up)>=HalfHeight-0.25);
    const auto* Layout=Root->GetPublicMapLayout();
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags|=RF_Transient;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* A=World->SpawnActor<APawn>(Layout->TownGate,FRotator::ZeroRotator,Spawn);
    auto* B=World->SpawnActor<APawn>(Layout->RoadMarker,FRotator::ZeroRotator,Spawn);
    APawn* Original=PC->GetPawn();
    AActor* OriginalViewTarget=PC->GetViewTarget();
    ON_SCOPE_EXIT {
        PC->UnPossess();
        if (IsValid(Original)) PC->Possess(Original);
        if (IsValid(OriginalViewTarget)) PC->SetViewTarget(OriginalViewTarget);
        if (A) A->Destroy();
        if (B) B->Destroy();
        Map->RefreshBinding();
    };
    if (!A || !B) return false;
    // A plain APawn has no scene root. Give each test pawn an actual pose to sample.
    for (auto* P : {A,B})
    {
        if (!P->GetRootComponent())
        {
            auto* Anchor=NewObject<USceneComponent>(P);
            P->SetRootComponent(Anchor);
            Anchor->RegisterComponent();
        }
    }
    A->SetActorLocation(Layout->TownGate);
    B->SetActorLocation(Layout->RoadMarker);
    PC->Possess(A);
    Map->SetMapVisible(true);
    Map->RefreshBinding();
    const auto Generation=Map->GetBindingGeneration();
    auto* First=Map->GetDisplayedTarget();
    if (!TestNotNull(TEXT("First pawn captured to a fresh texture"),First)) return false;
    if (!TestTrue(TEXT("Read actual D3D12 map render"),Read(First))) return false;
    const auto FirstView=Pixels;
    FString ReportDirectory;
    if (FParse::Value(FCommandLine::Get(),TEXT("ReportExportPath="),ReportDirectory))
    {
        TArray64<uint8> Png;
        FImageUtils::PNGCompressImageArray(First->SizeX,First->SizeY,Pixels,Png);
        const FString Output=FPaths::Combine(ReportDirectory,TEXT("B03Minimap.png"));
        TestTrue(TEXT("Persist rendered minimap for observation"),FFileHelper::SaveArrayToFile(Png,*Output));
    }
    TestTrue(TEXT("Town outline appears in the capture"),TownPixels()>8);
    TestTrue(TEXT("Forest outline appears in the capture"),ForestPixels()>8);
#if PLATFORM_WINDOWS
    int32 Captures=0;
    const auto Handle=FMapPresentationTrace::Observed().AddLambda(
        [&](const USphericalMinimapComponent& Changed,const FMapPresentationTrace& Event)
        {
            if (&Changed==Map && Event.Point==FMapPresentationTrace::EPoint::Captured) ++Captures;
        });
    ON_SCOPE_EXIT { FMapPresentationTrace::Observed().Remove(Handle); };
#endif
    Map->RotateMap({35,-16});
    Map->ZoomMap(1.f);
    Map->RefreshChangedControls();
    TestTrue(TEXT("Rotation and zoom change the captured projection"),Read(First) && Pixels!=FirstView);
    TestEqual(TEXT("Map controls leave the pawn in place"),A->GetActorLocation(),Layout->TownGate);
#if PLATFORM_WINDOWS
    TestEqual(TEXT("Rotation and zoom share one input capture"),Captures,1);
    A->SetActorLocation(Layout->RoadMarker);
    Map->TickComponent(1.f/30.f,LEVELTICK_All,&Map->PrimaryComponentTick);
    TestEqual(TEXT("Passive movement cannot recapture the same binding this frame"),Captures,1);
    Map->RefreshBinding();
    TestEqual(TEXT("An explicit refresh still sees the moved pawn"),Captures,2);
#endif
    Map->SetMapVisible(false);
    TestNull(TEXT("Hidden map cannot display retired pixels"),Map->GetDisplayedTarget());
    Map->SetMapVisible(true);
    auto* Shown=Map->GetDisplayedTarget();
    TestTrue(TEXT("Showing resamples to a fresh target"),Shown && Shown!=First && Map->GetBindingGeneration()>Generation);
    PC->Possess(B);
    auto* Rebound=Map->GetDisplayedTarget();
    TestTrue(TEXT("New pawn cannot inherit the old texture"),Rebound && Rebound!=Shown && Read(Rebound));
    int32 Rigs=0;
    for (TActorIterator<ASphericalMinimapRig> It(World);It;++It) ++Rigs;
    TestEqual(TEXT("Only one display rig belongs to the local world"),Rigs,1);
    PC->UnPossess();
    TestNull(TEXT("Unpossessed player immediately invalidated"),Map->GetDisplayedTarget());
    return true;
}
#endif
