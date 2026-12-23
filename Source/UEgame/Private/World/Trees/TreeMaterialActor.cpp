#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeMotionComponent.h"
#include "World/Trees/TreeGeometryComponent.h"

ATreeMaterialActor::ATreeMaterialActor()
{
    PrimaryActorTick.bCanEverTick=false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("MaterialFrame")));
    MotionDriver=CreateDefaultSubobject<UTreeMotionComponent>(TEXT("Motion"));
}

void ATreeMaterialActor::ApplyPreparedMaterial(FTreeMaterialState&& State,UTreeGeometryComponent* Installed)
{
    Material=MoveTemp(State);
    Active=Installed;
    Active->SetVisibility(true);
}

void ATreeMaterialActor::ResetForRun()
{
    MotionDriver->StopMotion();
    if (IsValid(Active)) Active->DestroyComponent();
    Active=nullptr;
    Material={};
}
