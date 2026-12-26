#pragma once
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "SphericalMinimapWidget.generated.h"
class UTextureRenderTarget2D;
class SImage;
UCLASS()
class USphericalMinimapWidget final : public UUserWidget
{
    GENERATED_BODY()
public:
    DECLARE_DELEGATE_OneParam(FRotate,FVector2D);
    DECLARE_DELEGATE_OneParam(FZoom,float);
    FRotate RotateRequested;
    FZoom ZoomRequested;
    void SetTarget(UTextureRenderTarget2D* Texture);
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
#endif
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry&,const FPointerEvent&) override;
    virtual FReply NativeOnMouseMove(const FGeometry&,const FPointerEvent&) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry&,const FPointerEvent&) override;
    virtual FReply NativeOnMouseWheel(const FGeometry&,const FPointerEvent&) override;
private:
    FSlateBrush Brush;
    TSharedPtr<SImage> Image;
};
