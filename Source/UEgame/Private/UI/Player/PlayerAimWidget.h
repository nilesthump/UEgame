#pragma once
#include "Blueprint/UserWidget.h"
#include "PlayerAimWidget.generated.h"

UCLASS()
class UPlayerAimWidget final : public UUserWidget
{
    GENERATED_BODY()
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
public:
    DECLARE_MULTICAST_DELEGATE_ThreeParams(FPaintObserver,const UPlayerAimWidget&,const FSlateRect&,bool);
    static FPaintObserver& OnAimPaint();
private:
    TWeakPtr<SWidget> AimGlyph;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
#endif
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
};
