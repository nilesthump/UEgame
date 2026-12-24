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

// Unscaled pivots let the arm end points follow the head without inheriting
// the non-uniform scale of a cylinder or a stretched sphere.
USceneComponent* ChildPivot(ACharacter& Owner,USceneComponent* Parent)
{
    auto* Pivot=NewObject<USceneComponent>(&Owner);
    Pivot->SetupAttachment(Parent);
    Pivot->RegisterComponent();
    return Pivot;
}

void PlaceSegment(UStaticMeshComponent& Part,FVector A,FVector B,double Radius)
{
    const FVector Length=B-A;
    Part.SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZ(Length).ToQuat(),(A+B)*.5,
        FVector(Radius/50.,Radius/50.,(Length.Size()+1.35*Radius)/100.)));
}

double ChildInhale(double At,double Duration)
{
    if (At<=0 || At>=Duration) return 0.;
    return FMath::Square(FMath::Sin(UE_DOUBLE_PI*At/Duration));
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
    if (ChestPivot) return;
    const FLinearColor Blue(.1,.31,.9),Skin(1,.63,.4),Denim(.07,.13,.3),Brown(.14,.052,.021);
    auto* Base=GetRootComponent();
    ChestPivot=ChildPivot(*this,Base);
    HeadPivot=ChildPivot(*this,ChestPivot);
    Torso=EncounterShape(*this,Data,ChestPivot,false,{0,0,25},{.273,.304,.5},Blue);
    Head=EncounterShape(*this,Data,HeadPivot,true,{},{.35,.35,.35},Skin);
    EncounterShape(*this,Data,HeadPivot,true,{-.7,0,8.1},{.356,.357,.222},Brown);
    EncounterShape(*this,Data,HeadPivot,true,{15.3,0,-7},{.026,.058,.034},{.24,.045,.018});
    Hips=EncounterShape(*this,Data,Base,true,{},{.24,.294,.21},Denim);
    for (int32 I=0;I<2;++I)
    {
        const double Side=I ? 1. : -1.;
        auto* Lid=EncounterShape(*this,Data,HeadPivot,true,{16.4,5.8*Side,0},{.023,.077,.014},Brown);
        Lid->SetRelativeRotation(FRotator(0,0,Side*16.));
        Tears[I]=EncounterShape(*this,Data,HeadPivot,true,{15.6,6.9*Side,-3.2},{.024,.023,.056},{.3,.84,1.});
        UpperArm[I]=EncounterShape(*this,Data,ChestPivot,true,{},FVector::OneVector,Blue);
        Forearm[I]=EncounterShape(*this,Data,ChestPivot,true,{},FVector::OneVector,Skin);
        Hands[I]=EncounterShape(*this,Data,ChestPivot,true,{},{.125,.09,.145},Skin);
        Thighs[I]=EncounterShape(*this,Data,Base,true,{},FVector::OneVector,Denim);
        Shins[I]=EncounterShape(*this,Data,Base,true,{},FVector::OneVector,Denim);
        Shoes[I]=EncounterShape(*this,Data,Base,true,{},{.18,.105,.09},Brown);
    }
    PlaceLowerBody();
    PoseUpperBody();
}

void AEncounterChild::PlaceLowerBody()
{
    const bool Fallen=bShowingAftermath;
    const FVector Seat=Fallen ? FVector(25,0,-39) : FVector(-8,0,-44);
    Hips->SetRelativeLocation(Seat);
    for (int32 I=0;I<2;++I)
    {
        const double Side=I ? 1. : -1.;
        const FVector Hip=Seat+FVector(0,7*Side,0);
        const FVector Knee=Fallen ? FVector(50,11*Side,-41) : FVector(14,12*Side,-22+Side*3);
        const FVector Ankle=Fallen ? FVector(76,10*Side,-50) : FVector(12,8*Side,-50);
        PlaceSegment(*Thighs[I],Hip,Knee,7.5);
        PlaceSegment(*Shins[I],Knee,Ankle,5.8);
        Shoes[I]->SetRelativeLocation(Ankle+FVector(4,0,-1));
    }
}

void AEncounterChild::PoseUpperBody()
{
    const bool Fallen=bShowingAftermath;
    // Two short catches of breath, then a slower sag. Only presentation moves.
    const double Catch=ChildInhale(BreathSeconds,.42)+.68*ChildInhale(BreathSeconds-.48,.34);
    const double Sigh=ChildInhale(BreathSeconds-.72,1.38);
    ChestPivot->SetRelativeLocationAndRotation(Hips->GetRelativeLocation(),
        FRotator(Fallen ? 88. : -8.+3.*Catch-1.6*Sigh,0,0));
    HeadPivot->SetRelativeLocationAndRotation({2,0,68},FRotator(Fallen ? 0. : -18.-10.*Catch+2.*Sigh,0,0));
    for (int32 I=0;I<2;++I)
    {
        const double Side=I ? 1. : -1.;
        const FVector Shoulder(1,13*Side,44+1.8*Catch);
        const FVector Elbow=Fallen ? FVector(-5,20*Side,26) : FVector(18,15*Side,55+2.*Catch);
        const FVector Hand=Fallen ? FVector(-5,21*Side,7) :
            HeadPivot->GetRelativeTransform().TransformPosition(FVector(3,15*Side,8));
        PlaceSegment(*UpperArm[I],Shoulder,Elbow,5.4);
        PlaceSegment(*Forearm[I],Elbow,Hand,4.3);
        Hands[I]->SetRelativeLocationAndRotation(Hand,FRotator(Fallen ? 0. : -20.,0,Side*20.));
    }
}

void AEncounterChild::ShowCondition(float DeltaSeconds)
{
    if (bShowingAftermath || !IsValid(Life) || !Life->GetBinding().Run || !IsValid(ChestPivot)) return;
    if (!Life->IsAlive())
    {
        bShowingAftermath=true;
        BreathSeconds=0.;
        for (auto& Tear:Tears) Tear->SetVisibility(false);
        PlaceLowerBody();
        PoseUpperBody();
        return;
    }
    if (DeltaSeconds<=0 || !FMath::IsFinite(DeltaSeconds)) return;
    BreathSeconds=FMath::Fmod(BreathSeconds+DeltaSeconds,2.1);
    PoseUpperBody();
}

bool AEncounterChild::GetAftermathPoints(FVector& TorsoLocation,FVector& HeadLocation) const
{
    // A fatal batch can settle before the next AI tick applies the fallen pose.
    if (!bShowingAftermath || !IsValid(Life) || !Life->GetBinding().Run || Life->IsAlive() ||
        !IsValid(Torso) || !IsValid(Head) ||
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
