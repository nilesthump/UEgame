#include "Environment/GrassPatchActor.h"
#include "Environment/EnvironmentConfig.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

AGrassPatchActor::AGrassPatchActor()
{
    PrimaryActorTick.bCanEverTick=false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Anchor")));
    Patch=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Grass"));
    Remnant=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Deadwood"));
    for (UStaticMeshComponent* Part : {Patch.Get(),Remnant.Get()})
    {
        Part->SetupAttachment(RootComponent);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCastShadow(false);
    }
}

bool AGrassPatchActor::ApplyLayout(const FGrassLayout& Layout,const UEnvironmentConfig& Config)
{
    if (!Layout.Entity || !Layout.Transform.IsValid() || !Layout.Transform.GetScale3D().Equals(FVector::OneVector) ||
        !IsValid(Config.PatchMesh) || !SetActorTransform(Layout.Transform)) return false;
    const double Width=Config.GrassWidthCm*(Layout.bShoot ? .23 : 1.);
    const double Height=Config.GrassHeightCm*(Layout.bShoot ? 1.8 : 1.);
    Patch->SetStaticMesh(Config.PatchMesh);
    Patch->SetRelativeLocation(FVector(0,0,Height*.5));
    Patch->SetRelativeScale3D(FVector(Width,Width,Height)*.01);
    Patch->SetMaterial(0,Config.Surface);
    Remnant->SetVisibility(Layout.bDeadwood);
    if (Layout.bDeadwood)
    {
        Remnant->SetStaticMesh(Config.PatchMesh);
        Remnant->SetRelativeLocation(FVector(-Width,0,Height*.7));
        Remnant->SetRelativeScale3D(FVector(.11,.09,Height*.014));
        auto* Dark=Remnant->CreateDynamicMaterialInstance(0,Config.Surface);
        if (!Dark) return false;
        Dark->SetVectorParameterValue(TEXT("Color"),FLinearColor(.05f,.025f,.015f));
    }
    Binding=Layout;
    return true;
}

bool AGrassPatchActor::CaptureFuelGeometry(FTreeMotionSample& Out) const
{
    if (!Binding.Entity || !GetActorTransform().Equals(Binding.Transform) ||
        !IsValid(Patch) || !IsValid(Patch->GetStaticMesh()) || !Patch->IsRegistered() ||
        Patch->IsQueryCollisionEnabled() || Patch->CanEverAffectNavigation()) return false;
    Out={};
    Out.Key={Binding.Entity,1,1,1};
    Out.Lineage=Binding.Entity;
    Out.Begin=Out.End=Binding.Transform;
    const FBox Box=Patch->GetStaticMesh()->GetBoundingBox().TransformBy(Patch->GetRelativeTransform());
    FTreeRegionSample& Shape=Out.Regions.AddDefaulted_GetRef();
    Shape.Region=1;
    for (int32 I=0;I<8;++I)
        Shape.LocalCm.Add({I&1 ? Box.Max.X : Box.Min.X,I&2 ? Box.Max.Y : Box.Min.Y,I&4 ? Box.Max.Z : Box.Min.Z});
    Shape.Indices={0,2,3,0,3,1,4,5,7,4,7,6,0,1,5,0,5,4,2,6,7,2,7,3,0,4,6,0,6,2,1,3,7,1,7,5};
    Shape.VolumeCm3=Box.GetVolume();
    return Shape.VolumeCm3>0;
}

void AGrassPatchActor::ResetForRun()
{
    Binding={};
    Destroy();
}
