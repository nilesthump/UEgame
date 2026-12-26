#include "World/Spherical/SphericalMinimapComponent.h"
#include "World/Spherical/SphericalMinimapRig.h"
#include "World/Spherical/MapPresentationTrace.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "UI/Spherical/SphericalMinimapWidget.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

USphericalMinimapComponent::USphericalMinimapComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    PrimaryComponentTick.TickInterval = 1.f/30.f;
}
void USphericalMinimapComponent::Invalidate()
{
    ++Generation;
    Pawn.Reset();
    Run = Recovery = Revision = 0;
    PreviousNormal = PreviousHeading = FVector::ZeroVector;
    bDirty = true;
    if (Widget) Widget->SetTarget(nullptr);
    if (Rig.IsValid()) Rig->ClearFrame();
}
void USphericalMinimapComponent::BindSpatial(ASphericalWorldRoot* InRoot,UExperimentSubsystem* InHost)
{
    auto* Controller=Cast<APlayerController>(GetOwner());
    if (InRoot && Controller && !PawnChangedHandle.IsValid())
        PawnChangedHandle=Controller->GetOnNewPawnNotifier().AddUObject(this,&USphericalMinimapComponent::OnPawnChanged);
    if (Root.Get() != InRoot || Host.Get() != InHost)
    {
        Invalidate();
        if (!InRoot || (Rig.IsValid() && Rig->GetWorld()!=InRoot->GetWorld())) ReleaseDisplay();
        Root=InRoot;
        Host=InHost;
        Orientation=FQuat::Identity;
        Distance=165.f;
    }
    RefreshBinding();
}
void USphericalMinimapComponent::OnPawnChanged(APawn* NewPawn)
{
    if (Run && (!NewPawn || Pawn.Get()!=NewPawn)) Invalidate();
    if (NewPawn) RefreshBinding();
}
void USphericalMinimapComponent::SetMapVisible(bool bVisible)
{
    if (bRequested==bVisible) return;
    bRequested=bVisible;
    Invalidate();
    if (bVisible) RefreshBinding();
}
void USphericalMinimapComponent::RotateMap(FVector2D Delta)
{
    if (!Run || !bRequested || Delta.ContainsNaN() || Delta.IsZero()) return;
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    const FQuat Before=Orientation;
#endif
    Orientation=(FQuat(FVector::RightVector,FMath::DegreesToRadians(Delta.X*0.5)) *
                 FQuat(FVector::ForwardVector,FMath::DegreesToRadians(Delta.Y*0.5)) * Orientation).GetNormalized();
    bDirty=true;
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    if (FMapPresentationTrace::Observed().IsBound() && !Delta.IsZero())
        FMapPresentationTrace::Observed().Broadcast(*this,{FMapPresentationTrace::EPoint::Rotated,Orientation,Distance,
            FMath::RadiansToDegrees(Before.AngularDistance(Orientation))});
#endif
}
void USphericalMinimapComponent::ZoomMap(float Steps)
{
    if (!Run || !bRequested || !FMath::IsFinite(Steps)) return;
    const float Before=Distance;
    Distance=FMath::Clamp(Distance-Steps*8.f,105.f,260.f);
    if (Distance==Before) return;
    bDirty=true;
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    if (FMapPresentationTrace::Observed().IsBound() && Steps!=0.f)
        FMapPresentationTrace::Observed().Broadcast(*this,{FMapPresentationTrace::EPoint::Zoomed,Orientation,Distance,
            double(Before-Distance)});
#endif
}
void USphericalMinimapComponent::RefreshChangedControls()
{
    // Merge wheel, stick and drag input before drawing. Passive position
    // changes still use the regular rate-limited component tick.
    if (bDirty && Run && bRequested) RefreshBinding();
}
void USphericalMinimapComponent::RefreshBinding()
{
    RefreshDisplay(false);
}
void USphericalMinimapComponent::RefreshDisplay(bool bPassive)
{
    auto* PC=Cast<APlayerController>(GetOwner());
    const auto View=Host.IsValid() ? Host->View() : TOptional<experiment::ExperimentViewProjection>{};
    APawn* CurrentPawn=IsValid(PC) ? PC->GetPawn() : nullptr;
    const auto* Frame=Root.IsValid() ? Root->GetResolvedFrame() : nullptr;
    if (!bRequested || !View.IsSet() || !Frame || !PC || !PC->IsLocalController() || !PC->GetLocalPlayer() ||
        !IsValid(CurrentPawn) || CurrentPawn->GetWorld()!=GetWorld() || CurrentPawn->GetController()!=PC ||
        Root->GetWorld()!=GetWorld() || Host->GetGameInstance()!=GetWorld()->GetGameInstance() ||
        !Host->IsCurrentBinding(Cast<AExperimentWorldDirector>(Root->GetOwner()),View->runId) ||
        (View->phase!=experiment::ExperimentPhase::Rescue && View->phase!=experiment::ExperimentPhase::Revisit))
    {
        if (Run) Invalidate();
        return;
    }
    const auto Projection=experiment::SphericalMath::TryProject(*Frame,
        FSphericalDataMapper::Meters(CurrentPawn->GetActorLocation()),FSphericalDataMapper::Direction(CurrentPawn->GetActorForwardVector()));
    if (!Projection) { if (Run) Invalidate(); return; }
    if (!Rig.IsValid() || !Widget || Pawn.Get()!=CurrentPawn || Run!=View->runId || Revision!=Root->GetSpatialRevision() ||
        Recovery!=View->recoveryGeneration)
    {
        Invalidate();
        if (!Rig.IsValid()) Rig=GetWorld()->SpawnActor<ASphericalMinimapRig>();
        if (!Widget)
        {
            Widget=CreateWidget<USphericalMinimapWidget>(PC);
            if (!Widget) return;
            Widget->RotateRequested.BindUObject(this,&USphericalMinimapComponent::RotateMap);
            Widget->ZoomRequested.BindUObject(this,&USphericalMinimapComponent::ZoomMap);
            Widget->SetTarget(nullptr);
            if (!Widget->AddToPlayerScreen(1)) { Widget=nullptr; return; }
            Widget->SetPositionInViewport(FVector2D(-16,16),false);
            Widget->SetDesiredSizeInViewport(FVector2D(240,240));
            // Both size and offset setters reset the anchors in UE 5.6.
            Widget->SetAnchorsInViewport(FAnchors(1,0));
            Widget->SetAlignmentInViewport(FVector2D(1,0));
        }
        if (!Rig.IsValid()) return;
        Run=View->runId;
        Recovery=View->recoveryGeneration;
        Revision=Root->GetSpatialRevision();
        Pawn=CurrentPawn;
        Rig->BeginBinding(Run,Generation,Root->GetPublicMapLayout()->TownColor,Root->GetPublicMapLayout()->ForestColor);
    }
    // Keep invalidation and rebinding live even if input already drew this
    // frame. Only defer passive motion on an unchanged, valid binding.
    if (bPassive && !bDirty && LastCaptureFrame==GFrameCounter) return;
    const auto ToMap=[Frame](experiment::Vec3d V)
    {
        const FVector W=FSphericalDataMapper::ToVector(V);
        return FVector(W|FSphericalDataMapper::ToVector(Frame->east),W|FSphericalDataMapper::ToVector(Frame->north),
                       W|FSphericalDataMapper::ToVector(Frame->up));
    };
    FSphericalMapFrame Display;
    Display.Run=Run;
    Display.Generation=Generation;
    Display.Player=ToMap(Projection->unitNormal);
    if (Projection->tangentHeading) Display.Heading=ToMap(*Projection->tangentHeading);
    else
    {
        Display.Heading=FVector::VectorPlaneProject(PreviousHeading,Display.Player).GetSafeNormal();
        if (Display.Heading.IsNearlyZero())
        {
            const FVector Axis=FMath::Abs(Display.Player.Y)<0.9 ? FVector::RightVector : FVector::ForwardVector;
            Display.Heading=FVector::VectorPlaneProject(Axis,Display.Player).GetSafeNormal();
        }
    }
    if (!bDirty && PreviousNormal.Equals(Display.Player,1e-7) && PreviousHeading.Equals(Display.Heading,1e-7) &&
        !Rig->NeedsInitialRefresh()) return;
    const auto* Layout=Root->GetPublicMapLayout();
    const auto ProjectStatic=[&](FVector Point)
    {
        auto P=experiment::SphericalMath::TryProject(*Frame,FSphericalDataMapper::Meters(Point),{});
        return P ? ToMap(P->unitNormal) : FVector::ZeroVector;
    };
    Display.TownGate=ProjectStatic(Layout->TownGate);
    Display.RoadMarker=ProjectStatic(Layout->RoadMarker);
    for (auto P : Layout->TownOutline) Display.Town.Add(ProjectStatic(P));
    for (auto P : Layout->ForestOutline) Display.Forest.Add(ProjectStatic(P));
    if (!Rig->Draw(Display,Orientation,Distance)) return;
    LastCaptureFrame=GFrameCounter;
    Widget->SetTarget(Rig->GetRenderedTarget());
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    if (FMapPresentationTrace::Observed().IsBound())
        FMapPresentationTrace::Observed().Broadcast(*this,{FMapPresentationTrace::EPoint::Captured,Orientation,Distance});
#endif
    PreviousNormal=Display.Player;
    PreviousHeading=Display.Heading;
    bDirty=false;
}
UTextureRenderTarget2D* USphericalMinimapComponent::GetDisplayedTarget() const
{
    return Rig.IsValid() && Run ? Rig->GetRenderedTarget() : nullptr;
}
void USphericalMinimapComponent::TickComponent(float DeltaTime,ELevelTick Type,FActorComponentTickFunction* Tick)
{
    Super::TickComponent(DeltaTime,Type,Tick);
    RefreshDisplay(true);
}
void USphericalMinimapComponent::ReleaseDisplay()
{
    if (Widget)
    {
        Widget->RotateRequested.Unbind();
        Widget->ZoomRequested.Unbind();
        Widget->RemoveFromParent();
        Widget=nullptr;
    }
    if (Rig.IsValid()) Rig->Destroy();
    Rig.Reset();
}
void USphericalMinimapComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* Controller=Cast<APlayerController>(GetOwner()))
        Controller->GetOnNewPawnNotifier().Remove(PawnChangedHandle);
    PawnChangedHandle.Reset();
    Invalidate();
    ReleaseDisplay();
    Host.Reset();
    Root.Reset();
    Super::EndPlay(Reason);
}
