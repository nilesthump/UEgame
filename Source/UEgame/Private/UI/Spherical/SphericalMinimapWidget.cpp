#include "UI/Spherical/SphericalMinimapWidget.h"
#include "Engine/TextureRenderTarget2D.h"
#include "InputCoreTypes.h"
#include "Widgets/Images/SImage.h"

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
