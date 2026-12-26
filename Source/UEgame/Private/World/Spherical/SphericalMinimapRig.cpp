#include "World/Spherical/SphericalMinimapRig.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ASphericalMinimapRig::ASphericalMinimapRig()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("MapOrigin")));
    GlobeRoot = CreateDefaultSubobject<USceneComponent>(TEXT("GlobeRoot"));
    GlobeRoot->SetupAttachment(RootComponent);
    Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("GlobeCapture"));
    Capture->SetupAttachment(RootComponent);
    Capture->SetRelativeRotation(FRotator(-90,0,0));
    Capture->FOVAngle = 39;
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    // Region colors come directly from the material and are independent of world exposure.
    Capture->CaptureSource = SCS_BaseColor;
    Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Capture->ShowFlags.SetAtmosphere(false);
    Capture->ShowFlags.SetFog(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
    Material = BasicMaterial.Object;
    auto MakePart = [&](const TCHAR* Name, UStaticMesh* Mesh)
    {
        auto* Part = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Part->SetupAttachment(GlobeRoot);
        Part->SetStaticMesh(Mesh);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetVisibleInSceneCaptureOnly(true);
        Part->SetVisibleInRayTracing(false);
        Part->bVisibleInReflectionCaptures = false;
        Part->bAffectDynamicIndirectLighting = false;
        Part->SetCastShadow(false);
        return Part;
    };
    Globe = MakePart(TEXT("Sphere"), SphereAsset.Object);
    Town = MakePart(TEXT("TownOutline"), CubeAsset.Object);
    Forest = MakePart(TEXT("ForestOutline"), CubeAsset.Object);
    Landmarks = MakePart(TEXT("PublicLandmarks"), SphereAsset.Object);
    Player = MakePart(TEXT("PlayerMarker"), CubeAsset.Object);
}

void ASphericalMinimapRig::ClearFrame()
{
    Run = Generation = 0;
    bCaptured = bAwaitingMaterials = false;
    FirstCaptureFrame = 0;
    Capture->TextureTarget = nullptr;
    Capture->ClearShowOnlyComponents();
    for (auto* Part : {Globe.Get(),Town.Get(),Forest.Get(),Landmarks.Get(),Player.Get()})
        Part->ClearInstances();
}

void ASphericalMinimapRig::BeginBinding(uint64 RunId, uint64 BindingGeneration, FLinearColor TownColor, FLinearColor ForestColor)
{
    ClearFrame();
    if (!RunId || !BindingGeneration || !Material) return;
    Run = RunId;
    Generation = BindingGeneration;
    auto Setup = [&](UInstancedStaticMeshComponent* Part, FLinearColor Color)
    {
        auto* Instance = UMaterialInstanceDynamic::Create(Material,this);
        Instance->SetVectorParameterValue(TEXT("Color"),Color);
        Part->SetMaterial(0,Instance);
        Capture->ShowOnlyComponent(Part);
    };
    Setup(Globe,FLinearColor(0.035f,0.095f,0.14f));
    Setup(Town,TownColor);
    Setup(Forest,ForestColor);
    Setup(Landmarks,FLinearColor(1.f,0.75f,0.2f));
    Setup(Player,FLinearColor::White);
    Globe->AddInstance(FTransform::Identity);
    auto* Target = NewObject<UTextureRenderTarget2D>(this);
    Target->ClearColor = FLinearColor(0.01f,0.02f,0.025f,1.f);
    // BaseColor captures write zero alpha. An RGB target displays opaque map pixels in Slate.
    Target->InitCustomFormat(384,384,PF_FloatR11G11B10,true);
    Capture->TextureTarget = Target;
}

namespace
{
void DrawOutline(UInstancedStaticMeshComponent* Part, const TArray<FVector>& Points)
{
    Part->ClearInstances();
    for (int32 I=0; I<Points.Num(); ++I)
    {
        const FVector A=Points[I], B=Points[(I+1)%Points.Num()];
        const int32 Steps=FMath::Max(1,FMath::CeilToInt(FMath::Acos(FMath::Clamp(A|B,-1.0,1.0))/0.08));
        FVector Prev=A*50.55;
        for (int32 Step=1; Step<=Steps; ++Step)
        {
            const FVector Next=FMath::Lerp(A,B,double(Step)/Steps).GetSafeNormal()*50.55;
            const FVector Edge=Next-Prev;
            Part->AddInstance(FTransform(Edge.Rotation(),(Prev+Next)*0.5,FVector(Edge.Size(),0.65,0.65)/100));
            Prev=Next;
        }
    }
}
}

bool ASphericalMinimapRig::NeedsInitialRefresh() const
{
    // A first capture can use a fallback while scene proxies or shaders
    // are being prepared. Their completion does not update our texture.
    // IsComplete also considers shader permutations outside this view
    // and can remain false even when this scene renders in full color.
    if (!bAwaitingMaterials || GFrameCounter==FirstCaptureFrame ||
        !Material || Material->IsCompiling()) return false;
    for (auto* Part : {Globe.Get(),Town.Get(),Forest.Get(),Landmarks.Get(),Player.Get()})
        if (!Part->IsRenderStateCreated() || !Part->GetStaticMesh() ||
            Part->GetStaticMesh()->IsCompiling() || Part->IsPSOPrecaching()) return false;
    return true;
}

bool ASphericalMinimapRig::Draw(const FSphericalMapFrame& Frame, FQuat Orientation, float Distance)
{
    if (!Run || Frame.Run!=Run || Frame.Generation!=Generation || !Capture->TextureTarget) return false;
    if (!bCaptured)
    {
        DrawOutline(Town,Frame.Town);
        DrawOutline(Forest,Frame.Forest);
        for (const auto& P : {Frame.TownGate,Frame.RoadMarker})
            Landmarks->AddInstance(FTransform(FQuat::Identity,P*51,FVector(0.022)));
    }
    Player->ClearInstances();
    const FQuat Pose=FRotationMatrix::MakeFromXZ(Frame.Heading,Frame.Player).ToQuat();
    Player->AddInstance(FTransform(Pose,Frame.Player*51.2,FVector(0.031,0.015,0.015)));
    Player->AddInstance(FTransform(Pose,Frame.Player*51.2+Frame.Heading*1.9,FVector(0.011)));
    GlobeRoot->SetRelativeRotation(Orientation);
    Capture->SetRelativeLocation(FVector(0,0,Distance));
    if (!bCaptured)
    {
        FirstCaptureFrame=GFrameCounter;
        bAwaitingMaterials=true;
    }
    else if (NeedsInitialRefresh()) bAwaitingMaterials=false;
    Capture->CaptureScene();
    bCaptured = true;
    return true;
}

UTextureRenderTarget2D* ASphericalMinimapRig::GetRenderedTarget() const
{
    return bCaptured ? Capture->TextureTarget.Get() : nullptr;
}
