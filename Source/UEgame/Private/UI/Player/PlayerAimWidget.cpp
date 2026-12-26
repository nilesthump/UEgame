#include "UI/Player/PlayerAimWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Rendering/DrawElements.h"
#include "UnrealClient.h"
#endif

TSharedRef<SWidget> UPlayerAimWidget::RebuildWidget()
{
    const auto Glyph=SNew(STextBlock).Text(FText::FromString(TEXT("+"))).Font(FCoreStyle::GetDefaultFontStyle("Bold",18))
        .ColorAndOpacity(FLinearColor::White).ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black);
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    AimGlyph=Glyph;
#endif
    return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[Glyph];
}

#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
UPlayerAimWidget::FPaintObserver& UPlayerAimWidget::OnAimPaint()
{
    static FPaintObserver Observer;
    return Observer;
}

int32 UPlayerAimWidget::NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& Clip,
    FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled) const
{
    const int32 Result=Super::NativePaint(Args,Geometry,Clip,Elements,Layer,Style,bParentEnabled);
    if (!OnAimPaint().IsBound()) return Result;
    // SObjectWidget paints the child before NativePaint. Report its actual
    // bounds in viewport pixels, without invalidating Slate or forcing a draw.
    auto* View=GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
    const auto Glyph=AimGlyph.Pin();
    const auto Area=Geometry.GetRenderBoundingRect();
    const auto Size=View && View->Viewport ? View->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
    const auto Bounds=Glyph ? Glyph->GetPaintSpaceGeometry().GetRenderBoundingRect() : FSlateRect();
    const bool bVisible=View && View->GetWindow() && View->GetWindow().Get()==Elements.GetRenderWindow() &&
        IsInViewport() && bParentEnabled && Style.GetColorAndOpacityTint().A>=1.f &&
        Glyph && Glyph->GetVisibility().IsVisible() && Bounds.Right>Bounds.Left && Bounds.Bottom>Bounds.Top &&
        Bounds.Left>=Clip.Left && Bounds.Top>=Clip.Top && Bounds.Right<=Clip.Right && Bounds.Bottom<=Clip.Bottom &&
        FMath::Abs(Area.Right-Area.Left-Size.X)<=1.f && FMath::Abs(Area.Bottom-Area.Top-Size.Y)<=1.f;
    const FSlateRect Local(Bounds.Left-Area.Left,Bounds.Top-Area.Top,Bounds.Right-Area.Left,Bounds.Bottom-Area.Top);
    OnAimPaint().Broadcast(*this,Local,bVisible);
    return Result;
}
#endif
