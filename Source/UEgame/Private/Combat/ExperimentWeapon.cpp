#include "Combat/ExperimentWeapon.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

AExperimentWeapon::AExperimentWeapon()
{
    PrimaryActorTick.bCanEverTick=false;
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponGeometry"));
    SetRootComponent(Visual);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetGenerateOverlapEvents(false);
}

bool AExperimentWeapon::InitializeWeapon(uint64 Entity,experiment::CombatEntityKey Key,ACharacter& Character,
    UExperimentCombatConfig& Data,bool bClub)
{
    if (Config || !Entity || !Key.run || !Key.entity || !Key.generation) return false;
    Runtime.Entity=Entity;
    Runtime.Bearer=Key;
    Runtime.bClub=bClub;
    Bearer=&Character;
    Config=&Data;
    Visual->SetStaticMesh(bClub ? Data.ClubMesh.Get() : Data.BladeMesh.Get());
    CommitAdvance(Character.GetActorLocation(),0);
    return true;
}

bool AExperimentWeapon::TryStartSwing(experiment::CombatActionKey Action,FVector Aim,FVector Up,
    bool bVertical,double CutLimitCm,uint64 TargetRevision)
{
    if (!Bearer.IsValid() || Runtime.bDropped || Runtime.Bearer!=Action.source || !Action.serial ||
        Aim.ContainsNaN() || !Aim.IsNormalized() || !Up.IsNormalized()) return false;
    FVector Side=FVector::CrossProduct(Up,Aim).GetSafeNormal();
    if (Side.IsNearlyZero()) Side=Bearer->GetActorRightVector();
    auto& Swing=Runtime.Swing.Emplace();
    Swing.Action=Swing.Cut.Action=Action;
    Swing.Cut.LimitCm=CutLimitCm;
    Swing.TargetRevision=TargetRevision;
    Swing.Aim=Aim;
    Swing.bVertical=bVertical;
    Swing.Axis=bVertical ? Side : FVector::CrossProduct(Aim,Side).GetSafeNormal();
    CommitAdvance(Bearer->GetActorLocation(),0);
    return true;
}

ECombatAttackPhase AExperimentWeapon::Phase() const
{
    if (!Runtime.Swing) return ECombatAttackPhase::Idle;
    if (!Runtime.bClub) return ECombatAttackPhase::Active;
    if (Runtime.Swing->Elapsed<Config->ClubWindupSeconds) return ECombatAttackPhase::Windup;
    if (Runtime.Swing->Elapsed<Config->ClubWindupSeconds+Config->ClubSeconds) return ECombatAttackPhase::Active;
    return ECombatAttackPhase::Recovery;
}

double AExperimentWeapon::PhaseEnd() const
{
    if (!Runtime.bClub) return Config->SwordSeconds;
    switch (Phase())
    {
    case ECombatAttackPhase::Windup: return Config->ClubWindupSeconds;
    case ECombatAttackPhase::Active: return Config->ClubWindupSeconds+Config->ClubSeconds;
    case ECombatAttackPhase::Recovery: return Config->ClubWindupSeconds+Config->ClubSeconds+Config->ClubRecoverySeconds;
    default: return 0.;
    }
}

double AExperimentWeapon::Remaining() const
{
    return Runtime.Swing ? PhaseEnd()-Runtime.Swing->Elapsed : 0;
}

double AExperimentWeapon::AngularTravel(double Dt) const
{
    const double Duration=Runtime.bClub ? Config->ClubSeconds : Config->SwordSeconds;
    const double Length=Runtime.bClub ? Config->ClubLengthCm : Config->SwordLengthCm;
    return Runtime.Swing ? FMath::DegreesToRadians(2*Config->HalfArcDegrees)*Length*Dt/Duration : 0.;
}

FCombatSegment AExperimentWeapon::SampleMotion(FVector Center,double Dt) const
{
    if (Runtime.bDropped || !Bearer.IsValid()) return Runtime.Segment;
    const double Length=Runtime.bClub ? Config->ClubLengthCm : Config->SwordLengthCm;
    const double Radius=Runtime.bClub ? Config->ClubRadiusCm : Config->SwordRadiusCm;
    FVector Grip,Tip;
    if (Runtime.Swing)
    {
        const auto& S=*Runtime.Swing;
        const double Duration=Runtime.bClub ? Config->ClubSeconds : Config->SwordSeconds;
        const double Windup=Runtime.bClub ? Config->ClubWindupSeconds : 0.;
        const double T=FMath::Clamp((S.Elapsed+Dt-Windup)/Duration,0.,1.);
        Grip=Center+S.Aim*Config->GripForwardCm;
        Tip=Grip+S.Aim.RotateAngleAxis((2*T-1)*Config->HalfArcDegrees,S.Axis)*Length;
    }
    else
    {
        Grip=Center+Bearer->GetActorRightVector()*Config->GripForwardCm;
        Tip=Grip+(Bearer->GetActorForwardVector()*.8+Bearer->GetActorUpVector()*.6)*Length;
    }
    return {Grip,Tip,Radius};
}

void AExperimentWeapon::Display()
{
    const auto& Segment=Runtime.Segment;
    const auto Delta=Segment.B-Segment.A;
    SetActorLocationAndRotation((Segment.A+Segment.B)*.5,Delta.Rotation());
    const double Diameter=2*Segment.Radius;
    SetActorScale3D(FVector(Delta.Size(),Diameter,Runtime.bClub ? Diameter : Diameter*.35)/100.);
}

void AExperimentWeapon::CommitAdvance(FVector Center,double Dt)
{
    Runtime.Segment=SampleMotion(Center,Dt);
    if (Runtime.Swing)
    {
        const double End=Runtime.bClub ?
            Config->ClubWindupSeconds+Config->ClubSeconds+Config->ClubRecoverySeconds : Config->SwordSeconds;
        Runtime.Swing->Elapsed=Dt>=Remaining() ? PhaseEnd() : Runtime.Swing->Elapsed+Dt;
        if (Runtime.Swing->Elapsed>=End) Runtime.Swing.Reset();
    }
    Display();
}

void AExperimentWeapon::CommitContact(experiment::CombatEntityKey Target)
{
    if (Runtime.Swing) Runtime.Swing->Damaged.push_back(Target);
}

void AExperimentWeapon::Drop(FVector Velocity)
{
    Runtime.Swing.Reset();
    Runtime.bDropped=true;
    Runtime.DropVelocity=Velocity;
}

void AExperimentWeapon::AdvanceDrop(FVector Gravity,double Dt)
{
    if (!Runtime.bDropped || Runtime.bResting) return;
    const FVector From=GetActorLocation();
    const FVector To=From+(Runtime.DropVelocity+Gravity*(.5*Dt))*Dt;
    Runtime.DropVelocity+=Gravity*Dt;
    const auto& S=Runtime.Segment;
    const auto Orientation=FQuat::FindBetweenNormals(FVector::UpVector,(S.B-S.A).GetSafeNormal());
    const auto Shape=FCollisionShape::MakeCapsule(S.Radius,(S.B-S.A).Size()*.5+S.Radius);
    FHitResult Hit;
    const bool bHit=GetWorld()->SweepSingleByObjectType(Hit,From,To,Orientation,
        FCollisionObjectQueryParams(ECC_WorldStatic),Shape);
    const auto Delta=bHit ? Hit.Location-From : To-From;
    Runtime.Segment.A+=Delta;
    Runtime.Segment.B+=Delta;
    if (bHit)
    {
        Runtime.bResting=true;
        Runtime.DropVelocity=FVector::ZeroVector;
    }
    Display();
}

bool AExperimentWeapon::TryAttach(ACharacter& Character,double ReachCm)
{
    if (!Runtime.bDropped || !Runtime.bResting || Bearer.Get()!=&Character || !(ReachCm>0) ||
        FVector::Dist(GetActorLocation(),Character.GetActorLocation())>ReachCm) return false;
    Runtime.bDropped=Runtime.bResting=false;
    CommitAdvance(Character.GetActorLocation(),0);
    return true;
}
