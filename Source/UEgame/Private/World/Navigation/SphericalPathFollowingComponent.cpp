#include "World/Navigation/SphericalPathFollowingComponent.h"
#include "AITypes.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include <cmath>

bool USphericalPathFollowingComponent::Feet(const USphericalNavigationComponent& Nav,
    const USphericalCharacterMovementComponent& Move,FVector& FeetWorld) const
{
    const auto* Character=Cast<ACharacter>(Move.GetOwner());
    if (!Character || !Character->GetCapsuleComponent()) return false;
    const auto* Capsule=Character->GetCapsuleComponent();
    const FVector Origin=Capsule->GetComponentLocation();
    const FVector Up=(Origin-Nav.GetSphereCenterCm()).GetSafeNormal();
    if (Up.IsNearlyZero()) return false;
    FeetWorld=Origin-Up*Capsule->GetScaledCapsuleHalfHeight();
    return true;
}

bool USphericalPathFollowingComponent::HasReachedWorldGoal(const USphericalNavigationComponent& Nav,
    const USphericalCharacterMovementComponent& Move,FSphericalMotionKey Key,FVector Goal,float AcceptanceCm) const
{
    const auto Chart=Nav.GetBinding();
    FVector Position;
    if (!FMath::IsFinite(AcceptanceCm) || AcceptanceCm<0 || Goal.ContainsNaN() || !Chart.Epoch ||
        Key!=Move.GetMotionKey() || Key.Run!=Chart.Run || Key.SpatialRevision!=Chart.SpatialRevision ||
        Key.RecoveryGeneration!=Chart.WorldGeneration || !Nav.AllowsNavigationMove() ||
        !Move.IsMotionGrounded() || !Feet(Nav,Move,Position)) return false;
    const FVector Root=Nav.GetSphereCenterCm(), A=Position-Root, B=Goal-Root;
    const double R=A.Length(), S=B.Length();
    if (R<=0 || S<=0 || FMath::Abs(R-S)>AcceptanceCm) return false;
    const double Angle=FMath::Atan2(FVector::CrossProduct(A/R,B/S).Length(),FVector::DotProduct(A/R,B/S));
    return std::hypot(Angle*(R+S)*0.5,R-S)<=AcceptanceCm;
}

FAIRequestID USphericalPathFollowingComponent::RequestSphericalRoute(USphericalNavigationComponent& Nav,
    USphericalCharacterMovementComponent& Move,FSphericalMotionKey Key,const FSphericalRoute& Route,float AcceptanceCm)
{
    const auto* Controller=Cast<AController>(GetOwner());
    if (!Controller || !Move.GetOwner() || Controller->GetPawn()!=Move.GetOwner() || !Nav.CanAcceptRoute(Route,*Move.GetOwner(),Key.BindingRevision) ||
        Key!=Move.GetMotionKey() || Key.Run!=Route.Binding.Run || Key.Entity!=Route.Entity ||
        Key.SpatialRevision!=Route.Binding.SpatialRevision || Key.RecoveryGeneration!=Route.Binding.WorldGeneration ||
        !(AcceptanceCm>0 && FMath::IsFinite(AcceptanceCm))) return FAIRequestID::InvalidRequest;
    const uint64 Serial=++RequestSerial;
    if (GetStatus()!=EPathFollowingStatus::Idle)
    {
        AbortMove(*this,FPathFollowingResultFlags::NewRequest,GetCurrentRequestId(),EPathFollowingVelocityMode::Keep);
        // A synchronous completion notification may already have installed a newer route.
        if (Serial!=RequestSerial || !Nav.IsRouteCurrent(Route)) return FAIRequestID::InvalidRequest;
    }
    if (!Nav.AcceptRouteIntent(Route,*Move.GetOwner(),Key.BindingRevision)) return FAIRequestID::InvalidRequest;
    Navigation=&Nav; Movement=&Move; Motion=Key; Active=Route;
    InvalidationObserver=Active.WorldPath->AddObserver(FNavigationPath::FPathObserverDelegate::FDelegate::CreateUObject(
        this,&USphericalPathFollowingComponent::OnWorldPathEvent));
    Cursor=1; RadiusCm=AcceptanceCm;
    Feet(Nav,Move,LastProgressFeet);
    LastTickSeconds=GetWorld()->GetTimeSeconds();
    NoProgressSeconds=0;
    CaptureSerial=Nav.GetCaptureSerial();
    FAIMoveRequest Request(Route.WorldGoal);
    Request.SetAcceptanceRadius(AcceptanceCm);
    Request.SetUsePathfinding(false);
    Request.SetProjectGoalLocation(false);
    Request.SetAllowPartialPath(false);
    const auto Id=Super::RequestMove(Request,Route.WorldPath);
    if (!Id.IsValid() && Serial==RequestSerial)
    {
        Route.WorldPath->RemoveObserver(InvalidationObserver); InvalidationObserver.Reset();
        Nav.ReleaseRoute(Route); Active={}; Navigation.Reset(); Movement.Reset();
    }
    return Id;
}

void USphericalPathFollowingComponent::PauseMove(FAIRequestID Id,EPathFollowingVelocityMode)
{
    if (Id.IsEquivalent(GetCurrentRequestId()) && Movement.IsValid()) Movement->CancelAgentMove(Motion);
    Super::PauseMove(Id,EPathFollowingVelocityMode::Keep);
}

void USphericalPathFollowingComponent::ResumeMove(FAIRequestID Id)
{
    if (Id.IsEquivalent(GetCurrentRequestId()) && GetStatus()==EPathFollowingStatus::Paused)
    {
        LastTickSeconds=GetWorld()->GetTimeSeconds();
        SetStatus(EPathFollowingStatus::Moving);
    }
}

void USphericalPathFollowingComponent::OnPathFinished(const FPathFollowingResult& Result)
{
    if (Active.WorldPath && InvalidationObserver.IsValid()) Active.WorldPath->RemoveObserver(InvalidationObserver);
    InvalidationObserver.Reset();
    if (Movement.IsValid()) Movement->CancelAgentMove(Motion);
    if (Navigation.IsValid()) Navigation->ReleaseRoute(Active);
    Active={}; Movement.Reset(); Navigation.Reset();
    Super::OnPathFinished(Result);
}

void USphericalPathFollowingComponent::OnWorldPathEvent(FNavigationPath* Changed,ENavPathEvent::Type Event)
{
    if (Event==ENavPathEvent::Invalidated && Active.WorldPath.Get()==Changed && GetStatus()!=EPathFollowingStatus::Idle)
        AbortMove(*this,FPathFollowingResultFlags::InvalidPath,GetCurrentRequestId(),EPathFollowingVelocityMode::Keep);
}

void USphericalPathFollowingComponent::UpdatePathSegment()
{
    auto* Move=Movement.Get();
    auto* Nav=Navigation.Get();
    FVector Position;
    if (!Move || !Nav || !Nav->IsRouteCurrent(Active) || Move->GetMotionKey()!=Motion || !Feet(*Nav,*Move,Position))
    {
        OnPathFinished(FPathFollowingResult(EPathFollowingResult::Aborted,FPathFollowingResultFlags::InvalidPath));
        return;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    const double Elapsed=FMath::Max(0.,Now-LastTickSeconds);
    LastTickSeconds=Now;
    const auto CurrentCapture=Nav->GetCaptureSerial();
    if (!Nav->AllowsNavigationMove() || CurrentCapture!=CaptureSerial)
    {
        CaptureSerial=CurrentCapture;
        LastProgressFeet=Position;
        if (!Nav->AllowsNavigationMove()) { Move->CancelAgentMove(Motion); return; }
    }
    else NoProgressSeconds+=Elapsed;
    const auto& Points=Active.WorldPath->GetPathPoints();
    while (Cursor<Points.Num()-1 && HasReachedWorldGoal(*Nav,*Move,Motion,Points[Cursor].Location,RadiusCm)) ++Cursor;
    if (Cursor==Points.Num()-1 && HasReachedWorldGoal(*Nav,*Move,Motion,Active.WorldGoal,RadiusCm))
    {
        OnPathFinished(FPathFollowingResult(EPathFollowingResult::Success));
        return;
    }
    if (FVector::DistSquared(Position,LastProgressFeet)>FMath::Square(3.0))
    {
        LastProgressFeet=Position; NoProgressSeconds=0;
    }
    else if (NoProgressSeconds>2)
        OnPathFinished(FPathFollowingResult(EPathFollowingResult::Blocked));
}

void USphericalPathFollowingComponent::FollowPathSegment(float)
{
    auto* Move=Movement.Get();
    auto* Nav=Navigation.Get();
    FVector Position;
    if (!Move || !Nav || !Nav->AllowsNavigationMove() || !Active.WorldPath || !Active.WorldPath->GetPathPoints().IsValidIndex(Cursor) ||
        !Feet(*Nav,*Move,Position)) return;
    const FVector Target=Active.WorldPath->GetPathPoints()[Cursor].Location;
    const FVector Up=(Position-Nav->GetSphereCenterCm()).GetSafeNormal();
    const FVector Tangent=FVector::VectorPlaneProject(Target-Position,Up);
    const float Strength=FMath::Clamp(Tangent.Length()/80.0,0.15,1.0);
    Move->SubmitAgentMove(Motion,Tangent.GetSafeNormal()*Strength);
}
