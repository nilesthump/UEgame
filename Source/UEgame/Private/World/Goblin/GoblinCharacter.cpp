#include "World/Goblin/GoblinCharacter.h"
#include "World/Goblin/GoblinConfig.h"
#include "World/Goblin/GoblinAIController.h"
#include "World/Goblin/GoblinBehaviorComponent.h"
#include "World/Goblin/UnarmedAttackComponent.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
UStaticMeshComponent* EncounterShape(ACharacter& Owner,UGoblinConfig& Data,USceneComponent* Parent,
    bool bRound,FVector Location,FVector Scale,FLinearColor Tint)
{
    auto* Shape=NewObject<UStaticMeshComponent>(&Owner);
    Shape->SetupAttachment(Parent);
    Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shape->SetCanEverAffectNavigation(false);
    Shape->SetGenerateOverlapEvents(false);
    Shape->SetStaticMesh(bRound ? Data.Sphere.Get() : Data.Cylinder.Get());
    Shape->SetRelativeLocation(Location);
    Shape->SetRelativeScale3D(Scale);
    if (auto* Surface=UMaterialInstanceDynamic::Create(Data.Material,&Owner))
    {
        Surface->SetVectorParameterValue(TEXT("Color"),Tint);
        Shape->SetMaterial(0,Surface);
    }
    Shape->RegisterComponent();
    return Shape;
}
}

AEncounterChild::AEncounterChild(const FObjectInitializer& Init)
    : Super(Init.SetDefaultSubobjectClass<USphericalCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    Life=CreateDefaultSubobject<UExperimentCombatantComponent>(TEXT("Life"));
    AutoPossessAI=EAutoPossessAI::Disabled;
    GetCapsuleComponent()->InitCapsuleSize(24,56);
    GetCharacterMovement()->bRunPhysicsWithNoController=true;
}

void AEncounterChild::ConfigureVisuals(UGoblinConfig& Data)
{
    Torso=EncounterShape(*this,Data,GetRootComponent(),false,{0,0,-18},{.38,.38,.66},{.1,.31,.9});
    Head=EncounterShape(*this,Data,Torso,true,{6,0,67},{1.,1.,.58},{1,.63,.4});
    for (int Side : {-1,1})
        EncounterShape(*this,Data,Torso,true,{36,26.*Side,52},{.37,.36,.35},{.96,.55,.3});
}

void AEncounterChild::ShowCondition()
{
    if (Life->IsAlive() || bShowingAftermath) return;
    Torso->SetRelativeLocationAndRotation({0,0,-32},FRotator(88,0,0));
    bShowingAftermath=true;
}

bool AEncounterChild::GetAftermathPoints(FVector& TorsoLocation,FVector& HeadLocation) const
{
    // A fatal batch can settle before the next AI tick applies the fallen pose.
    if (!bShowingAftermath || Life->IsAlive() || !IsValid(Torso) || !IsValid(Head) ||
        !Torso->IsRegistered() || !Head->IsRegistered() || !Torso->ShouldRender() || !Head->ShouldRender())
        return false;
    TorsoLocation=Torso->GetComponentLocation();
    HeadLocation=Head->GetComponentLocation();
    return true;
}

AGoblinCharacter::AGoblinCharacter(const FObjectInitializer& Init)
    : Super(Init.SetDefaultSubobjectClass<USphericalCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    Life=CreateDefaultSubobject<UExperimentCombatantComponent>(TEXT("Life"));
    Punch=CreateDefaultSubobject<UUnarmedAttackComponent>(TEXT("Punch"));
    Behavior=CreateDefaultSubobject<UGoblinBehaviorComponent>(TEXT("Behavior"));
    GetCapsuleComponent()->InitCapsuleSize(34,88);
    AIControllerClass=AGoblinAIController::StaticClass();
    AutoPossessAI=EAutoPossessAI::Disabled;
    bUseControllerRotationYaw=false;
    GetCharacterMovement()->bOrientRotationToMovement=false;
}

USphericalCharacterMovementComponent* AGoblinCharacter::Motion() const
{
    return CastChecked<USphericalCharacterMovementComponent>(GetCharacterMovement());
}

AGoblinAIController* AGoblinCharacter::Driver() const { return Cast<AGoblinAIController>(GetController()); }

void AGoblinCharacter::ConfigureVisuals(UGoblinConfig& Data)
{
    const FLinearColor Skin(.28,.56,.07);
    Torso=EncounterShape(*this,Data,GetRootComponent(),false,{0,0,-11},{.48,.54,1.15},{.25,.115,.05});
    EncounterShape(*this,Data,Torso,true,{7,0,63},{1.06,.98,.44},Skin);
    for (int Side : {-1,1})
    {
        EncounterShape(*this,Data,Torso,true,{0,48.*Side,66},{.46,.71,.13},Skin);
        EncounterShape(*this,Data,Torso,true,{55,16.*Side,64},{.13,.15,.065},{.85,.45,.06});
    }
    Fist=EncounterShape(*this,Data,GetRootComponent(),true,{14,28,0},FVector(Data.FistRadiusCm/50.),Skin);
}

void AGoblinCharacter::ShowCondition()
{
    if (!Life->IsAlive())
    {
        Torso->SetRelativeLocationAndRotation({0,0,-60},FRotator(90,0,0));
        Fist->SetVisibility(false);
    }
    else if (Punch->Phase()==ECombatAttackPhase::Idle) Fist->SetRelativeLocation({14,28,0});
    else Fist->SetWorldLocation(Punch->Sample(GetActorLocation(),0).B);
}
