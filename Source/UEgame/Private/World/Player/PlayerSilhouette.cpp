#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/PlayerDataMapper.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace PlayerSilhouette
{
enum EPart
{
    Coat,Belt,Hood,Face,Scarf,Satchel,Strap,
    LeftArm,LeftCuff,LeftHand,LeftThigh,LeftBoot,LeftFoot,
    RightArm,RightCuff,RightHand,RightThigh,RightBoot,RightFoot,
    PartCount
};
enum ECloth { Teal,Ink,Hide,Gold,WarmSkin,ClothCount };
const FLinearColor Colors[ClothCount]{
    {.035f,.29f,.29f},{.025f,.048f,.087f},{.24f,.085f,.036f},
    {1.f,.47f,.045f},{.91f,.54f,.31f}};
struct FPart { const TCHAR* Name; ECloth Cloth; bool bRound; };
constexpr FPart Pieces[]{
    {TEXT("TravelCoat"),Teal,false},{TEXT("WaistBelt"),Hide,false},
    {TEXT("TravelHood"),Ink,true},{TEXT("HoodOpening"),WarmSkin,true},
    {TEXT("TravelScarf"),Gold,false},{TEXT("TravelSatchel"),Hide,true},{TEXT("SatchelStrap"),Gold,false},
    {TEXT("LeftSleeve"),Teal,false},{TEXT("LeftBracer"),Hide,false},{TEXT("LeftGlove"),Ink,true},
    {TEXT("LeftLeg"),Ink,false},{TEXT("LeftBoot"),Hide,false},{TEXT("LeftSole"),Ink,true},
    {TEXT("RightSleeve"),Teal,false},{TEXT("RightBracer"),Hide,false},{TEXT("RightGlove"),Ink,true},
    {TEXT("RightLeg"),Ink,false},{TEXT("RightBoot"),Hide,false},{TEXT("RightSole"),Ink,true}};
static_assert(UE_ARRAY_COUNT(Pieces)==PartCount);

// Both engine primitives span 100 local cm. Test the final pose in each
// piece's own space, including its nonuniform scale and roll rotation.
bool CoversReticle(const UStaticMeshComponent& Part,bool bRound,FVector From,FVector To)
{
    const auto& Transform=Part.GetComponentTransform();
    const FVector A=Transform.InverseTransformPosition(From);
    const FVector B=Transform.InverseTransformPosition(To);
    constexpr double Radius=52.; // Small allowance for the centre marker.
    if (bRound) return FMath::PointDistToSegmentSquared(FVector::ZeroVector,A,B)<=Radius*Radius;
    return FMath::LineBoxIntersection(FBox(FVector(-Radius),FVector(Radius)),A,B,B-A);
}
}

void AExperimentCharacter::CreateSilhouette()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Round(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Straight(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Tint(TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
    Silhouette=CreateDefaultSubobject<USceneComponent>(TEXT("PlayerSilhouette"));
    Silhouette->SetupAttachment(GetCapsuleComponent());
    for (const auto& Piece:PlayerSilhouette::Pieces)
    {
        auto* Part=CreateDefaultSubobject<UStaticMeshComponent>(FName(Piece.Name));
        Part->SetupAttachment(Silhouette);
        Part->SetCanEverAffectNavigation(false);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetStaticMesh(Piece.bRound ? Round.Object : Straight.Object);
        Part->SetMaterial(0,Tint.Object);
        Part->SetVisibility(false);
        BodyParts.Add(Part);
    }
    Silhouette->SetVisibility(false);
}

void AExperimentCharacter::BeginPlay()
{
    Super::BeginPlay();
    using namespace PlayerSilhouette;
    UMaterialInstanceDynamic* Palette[ClothCount]{};
    for (int32 I=0;I<PartCount;++I)
    {
        const auto Cloth=Pieces[I].Cloth;
        auto*& Mat=Palette[Cloth];
        if (!Mat)
        {
            Mat=UMaterialInstanceDynamic::Create(BodyParts[I]->GetMaterial(0),this);
            if (Mat) Mat->SetVectorParameterValue(TEXT("Color"),Colors[Cloth]);
        }
        if (Mat) BodyParts[I]->SetMaterial(0,Mat);
    }
    RefreshSilhouette();
}

void AExperimentCharacter::RefreshSilhouette(const FMinimalViewInfo* View)
{
    using namespace PlayerSilhouette;
    // A collapsed boom hides the whole subtree. Never move the camera or
    // enable collision on a cosmetic part to solve a visibility problem.
    if (!PlayerConfig || Eye->IsActive() ||
        (View && FVector::DistSquared(View->Location,GetActorLocation())<FMath::Square(80.)))
    {
        if (Silhouette->IsVisible()) Silhouette->SetVisibility(false,true);
        return;
    }
    const FVector Aim=View ? View->Rotation.Vector() : GetControlRotation().Vector();
    const auto LocalAim=GetActorQuat().UnrotateVector(Aim);

    const auto* Move=PlayerMovement();
    const auto& D=Move->Dodge;
    const bool bDodge=Move->MovementMode==MOVE_Custom && Move->CustomMovementMode==1 &&
        D.Key==Move->GetMotionKey() && D.RemainingCm>0.;
    // The same values survive a player checkpoint. No animation timer or
    // extra authoritative dodge instance is required to resume the pose.
    const auto Params=FPlayerDataMapper::DodgeParameters(*PlayerConfig);
    const bool bRoll=bDodge && D.WindowEnd==D.Started.Seconds+Params.roll.protectedSeconds &&
        D.Speed==Params.roll.meters*100./Params.roll.movementSeconds;
    const double Length=(bRoll ? Params.roll.meters : Params.quickstep.meters)*100.;
    const double Progress=bDodge ? FMath::Clamp(1.-D.RemainingCm/Length,0.,1.) : 0.;
    const double Tuck=bRoll ? FMath::SmoothStep(0.,.19,FMath::Min(Progress,1.-Progress)) : 0.;
    const double Lunge=bRoll ? 0. : FMath::Sin(UE_DOUBLE_PI*Progress);
    const auto LocalHeading=bDodge ? GetActorQuat().UnrotateVector(D.Direction) : LocalAim;
    const FVector Forward=FPlayerDataMapper::Tangent(LocalHeading,FVector::UpVector,FVector::ForwardVector);
    const double Spin=bRoll ? 2.*UE_DOUBLE_PI*FMath::SmoothStep(.09,.91,Progress) : .43*Lunge;
    const FQuat Facing=FRotationMatrix::MakeFromXZ(Forward,FVector::UpVector).ToQuat();
    const FVector Pivot(0.,0.,-18.-23.*Tuck-8.*Lunge);
    Silhouette->SetRelativeTransform(FTransform(Facing*FQuat(FVector::RightVector,Spin),Pivot,
        FVector(GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()/88.)));

    // Cylinder axes join the actual joint positions. The hood and arms fold
    // inward through a roll while a quickstep keeps the chest facing ahead.
    const auto Place=[&](int32 I,FVector At,FVector Size,FQuat Turn=FQuat(0.,0.,0.,1.))
    {
        BodyParts[I]->SetRelativeTransform(FTransform(Turn,At,Size/100.));
    };
    const auto Limb=[&](int32 I,FVector A,FVector B,double Width)
    {
        Place(I,(A+B)*.5,{Width,Width,(B-A).Size()+2.},FRotationMatrix::MakeFromZ(B-A).ToQuat());
    };
    Place(Coat,{0,0,4},{32,41,53});
    Place(Belt,{0,0,-13},{34,43,7});
    Place(Scarf,{0,0,27},{37,44,9});
    const FVector Head(2.+19.*Tuck,0.,44.-21.*Tuck);
    Place(Hood,Head,{33,34,35});
    Place(Face,Head+FVector(11.,0.,-3.),{15,26,22});
    Place(Satchel,{-16,0,1},{12,33,30});
    Limb(Strap,{-18,-11,24},{-21,12,-13},4.);

    const double Speed=FVector::VectorPlaneProject(Move->Velocity,GetActorUpVector()).Size();
    const double Step=!bDodge && Move->IsMovingOnGround() && Speed>0. ?
        .54*FMath::Clamp(Speed/420.,0.,1.)*FMath::Sin(SamplePlayerWorldSeconds().value_or(0.)*13.) : 0.;
    const auto Link=[](double Radians,double Size)
    {
        return FVector(FMath::Sin(Radians)*Size,0.,-FMath::Cos(Radians)*Size);
    };
    for (int Side : {-1,1})
    {
        const int32 ArmIndex=Side<0 ? LeftArm : RightArm;
        const int32 LegIndex=Side<0 ? LeftThigh : RightThigh;
        const double Stride=Side*(Step+.67*Lunge);
        const FVector Hip(0.,10.*Side,-14.);
        const FVector Knee=Hip+Link(Stride+1.96*Tuck,23.);
        const FVector Ankle=Knee+Link(Stride-.28*Tuck-.38*Lunge,23.);
        Limb(LegIndex,Hip,Knee,17.);
        Limb(LegIndex+1,Knee,Ankle,16.);
        Place(LegIndex+2,Ankle+FVector(5.,0.,-3.),{28,17,12});
        const FVector Shoulder(0.,24.*Side,19.);
        const FVector Elbow=Shoulder+Link(-Stride-.22+.94*Tuck,22.);
        const FVector Hand=Elbow+Link(-Stride+.76+1.72*Tuck,20.);
        Limb(ArmIndex,Shoulder,Elbow,16.);
        Limb(ArmIndex+1,Elbow,Hand,13.);
        Place(ArmIndex+2,Hand,{15,14,16});
    }

    // A view switch or interruption can precede the next CalcCamera. The
    // arm pivot lies on that same centre ray even when the boom retracts.
    const FVector Origin=View ? View->Location : GetActorLocation()+GetActorUpVector()*PlayerConfig->EyeHeightCm
        -Aim*PlayerConfig->ArmLengthCm;
    const FVector End=Origin+Aim*(FVector::Dist(Origin,GetActorLocation())+
        2.*GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    bool bShow=true;
    for (int32 I=0;I<PartCount;++I)
        if (CoversReticle(*BodyParts[I],Pieces[I].bRound,Origin,End))
        {
            bShow=false;
            break;
        }
    if (Silhouette->IsVisible()!=bShow) Silhouette->SetVisibility(bShow,true);
}
