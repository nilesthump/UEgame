#include "UI/Spherical/SphericalMinimapWidget.h"
#include "Engine/TextureRenderTarget2D.h"
#include "InputCoreTypes.h"
#include "Widgets/Images/SImage.h"
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "World/Spherical/MapPresentationTrace.h"
#include "Rendering/DrawElements.h"

int32 USphericalMinimapWidget::NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,
    const FSlateRect& Clip,FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled) const
{
    // SObjectWidget paints the SImage child before invoking NativePaint.
    const int32 Result=Super::NativePaint(Args,Geometry,Clip,Elements,Layer,Style,bParentEnabled);
    if (FMapPresentationTrace::Painted().IsBound() && bParentEnabled && Image && Image->GetVisibility().IsVisible() &&
        Style.GetColorAndOpacityTint().A>=1.f && Image->GetRenderOpacity()>=1.f && Brush.GetResourceObject())
    {
        const auto Rect=Image->GetPaintSpaceGeometry().GetRenderBoundingRect();
        if (Rect.Left>=Clip.Left-.5f && Rect.Top>=Clip.Top-.5f &&
            Rect.Right<=Clip.Right+.5f && Rect.Bottom<=Clip.Bottom+.5f)
            FMapPresentationTrace::Painted().Broadcast(*this,Brush.GetResourceObject(),Elements.GetRenderWindow(),
                FIntRect(FMath::CeilToInt(Rect.Left),FMath::CeilToInt(Rect.Top),
                    FMath::FloorToInt(Rect.Right),FMath::FloorToInt(Rect.Bottom)));
    }
    return Result;
}
#endif

TSharedRef<SWidget> USphericalMinimapWidget::RebuildWidget()
{
    Brush.ImageSize = FVector2D(240,240);
    return SAssignNew(Image,SImage).Image(&Brush);
}

void USphericalMinimapWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    Image.Reset();
}
void USphericalMinimapWidget::SetTarget(UTextureRenderTarget2D* Texture)
{
    Brush.SetResourceObject(Texture);
    if (Image.IsValid()) Image->Invalidate(EInvalidateWidgetReason::Paint);
    SetVisibility(Texture ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}
FReply USphericalMinimapWidget::NativeOnMouseButtonDown(const FGeometry&,const FPointerEvent& E)
{
    if (E.GetEffectingButton()==EKeys::LeftMouseButton) return FReply::Handled().CaptureMouse(TakeWidget());
    return FReply::Unhandled();
}
FReply USphericalMinimapWidget::NativeOnMouseMove(const FGeometry&,const FPointerEvent& E)
{
    if (!HasMouseCapture()) return FReply::Unhandled();
    RotateRequested.ExecuteIfBound(E.GetCursorDelta());
    return FReply::Handled();
}
FReply USphericalMinimapWidget::NativeOnMouseButtonUp(const FGeometry&,const FPointerEvent& E)
{
    if (HasMouseCapture() && E.GetEffectingButton()==EKeys::LeftMouseButton) return FReply::Handled().ReleaseMouseCapture();
    return FReply::Unhandled();
}
FReply USphericalMinimapWidget::NativeOnMouseWheel(const FGeometry&,const FPointerEvent& E)
{
    ZoomRequested.ExecuteIfBound(E.GetWheelDelta());
    return FReply::Handled();
}
