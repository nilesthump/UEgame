#include "UI/Revisit/RevisitWidgets.h"
#include "Revisit/RevisitConfig.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Engine/Console.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UnrealClient.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

struct FRevisitTextLayout
{
    FVector2D Area{};
    TArray<FString> Rows;
    FSlateFontInfo Font;
    FVector2D Position{}, Size{};
    double Row{};
};

namespace
{
constexpr double MaxGap = experiment::RevisitMaximumPaintAge;
bool LayoutLine(const FString& Speaker, const FString& Body, FVector2D Area, bool bCard, FRevisitTextLayout& Out)
{
    if (!FSlateApplication::IsInitialized() || Speaker.IsEmpty() || Body.IsEmpty() ||
        Area.X < 400. || Area.Y < 280.) return false;
    const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    Out.Area = Area;
    const double Width = FMath::Min(Area.X * (bCard ? .41 : .84), bCard ? 620. : 980.);
    Out.Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), FMath::Clamp(FMath::RoundToInt(Area.Y / 41.), 15, 25));
    const auto Size = [&](const FString& Text) { return FVector2D(Measure->Measure(Text,Out.Font)); };
    const double Available = Width - 40.;
    if (Size(Speaker).X > Available) return false;
    // Each pass consumes at least one code unit. Keep Chinese closing punctuation
    // with its preceding character and never split a UTF-16 surrogate pair.
    const auto Closing = [](TCHAR C) { return FCString::Strchr(TEXT("，。！？、：；）》」』】”’"),C) != nullptr; };
    FString Row;
    Out.Row = Size(Speaker).Y + 7.;
    for (int32 Next = 0; Next < Body.Len();)
    {
        const int32 Start = Next++;
        if (uint32(Body[Start]) >= 0xd800 && uint32(Body[Start]) <= 0xdbff &&
            Next < Body.Len() && uint32(Body[Next]) >= 0xdc00 && uint32(Body[Next]) <= 0xdfff) ++Next;
        while (Next < Body.Len() && Closing(Body[Next])) ++Next;
        const FString Group = Body.Mid(Start,Next-Start);
        if (Size(Group).X > Available) return false;
        if (!Row.IsEmpty() && Size(Row+Group).X > Available)
        {
            // Avoid leaving the last one or two Chinese characters on their own.
            int32 Cut = Row.Len();
            if (Body.Len()-Start <= 3 && Cut >= 8)
            {
                const int32 Candidate = Cut-4;
                if (uint32(Row[Candidate]) >= 0x4e00 && uint32(Row[Candidate]) <= 0x9fff &&
                    Size(Row.Mid(Candidate)+Body.Mid(Start)).X <= Available) Cut = Candidate;
            }
            Out.Rows.Add(Row.Left(Cut));
            Row = Row.Mid(Cut);
        }
        Row += Group;
    }
    if (!Row.IsEmpty()) Out.Rows.Add(MoveTemp(Row));
    for (const auto& Text : Out.Rows) Out.Row = FMath::Max(Out.Row, Size(Text).Y + 7.);
    Out.Size = FVector2D(Width, 24. + (Out.Rows.Num()+1)*Out.Row);
    Out.Position = bCard ? FVector2D(.05*Area.X,.27*Area.Y) :
        FVector2D((Area.X-Width)*.5,Area.Y*.92-Out.Size.Y);
    return !Out.Rows.IsEmpty() && Out.Position.Y > 8. && Out.Position.Y+Out.Size.Y < Area.Y - 8.;
}

void Panel(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, FVector2D Position,
    FVector2D Size, FLinearColor Color)
{
    FSlateDrawElement::MakeBox(Elements,Layer,Geometry.ToPaintGeometry(Size,FSlateLayoutTransform(Position)),
        FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")),ESlateDrawEffect::None,Color);
}

void Letter(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, FVector2D Position,
    FVector2D Size, const FString& Text, const FSlateFontInfo& Font, FLinearColor Color)
{
    FSlateDrawElement::MakeText(Elements,Layer,Geometry.ToPaintGeometry(Size,FSlateLayoutTransform(Position)),
        Text,Font,ESlateDrawEffect::None,Color);
}
}

FRevisitViewport FRevisitViewport::Capture(UWorld* World)
{
    auto* Client = World ? World->GetGameViewport() : nullptr;
    if (!Client || !Client->Viewport || !Client->Viewport->HasFocus() || World->IsPaused() ||
        !FSlateApplication::IsInitialized() || FSlateApplication::Get().AnyMenusVisible() ||
        FSlateApplication::Get().GetActiveModalWindow().IsValid() ||
        (Client->ViewportConsole && Client->ViewportConsole->ConsoleActive())) return {};
    const auto Window = Client->GetWindow();
    const auto Native = Window ? Window->GetNativeWindow() : nullptr;
    const auto Widget = Client->GetGameViewportWidget();
    if (!Native || !Window->IsActive() || !Widget) return {};
    void* Handle = Native->GetOSWindowHandle();
#if PLATFORM_WINDOWS
    if (!Handle || !::IsWindowVisible(static_cast<HWND>(Handle)) || ::IsIconic(static_cast<HWND>(Handle))) return {};
#else
    if (!Handle || !Native->IsVisible() || Native->IsMinimized()) return {};
#endif
    const FIntPoint Pixels = Client->Viewport->GetSizeXY();
    if (Pixels.X <= 0 || Pixels.Y <= 0) return {};
    return {Client->Viewport,Window.Get(),Handle,Pixels,Widget->GetCachedGeometry().GetAccumulatedLayoutTransform().GetScale()};
}

bool FRevisitViewport::Accepts(const FGeometry& Geometry, const FSlateRect& Clip,
    const FSlateWindowElementList& Elements) const
{
    if (!Viewport || Elements.GetRenderWindow() != Window) return false;
    const auto Bounds = Geometry.GetRenderBoundingRect();
    return FMath::Abs(Bounds.Right-Bounds.Left-Size.X) <= 1.f &&
        FMath::Abs(Bounds.Bottom-Bounds.Top-Size.Y) <= 1.f &&
        Bounds.Left >= Clip.Left-.5f && Bounds.Right <= Clip.Right+.5f &&
        Bounds.Top >= Clip.Top-.5f && Bounds.Bottom <= Clip.Bottom+.5f;
}

bool FRevisitFrame::Current(UWorld* World) const
{
    return Target.Viewport && Serial && GFrameCounter <= Serial+1 &&
        FPlatformTime::Seconds()-DrawnAt <= MaxGap && Target == FRevisitViewport::Capture(World);
}

TSharedRef<SWidget> UTimeSkipWidget::RebuildWidget() { return SNew(SBox); }
void UTimeSkipWidget::SetFade(float Opacity)
{
    Alpha = FMath::Clamp(Opacity,0.f,1.f);
    ForceVolatile(true);
    SetVisibility(ESlateVisibility::HitTestInvisible);
}
bool UTimeSkipWidget::HasPainted(float Opacity) const
{
    return Alpha == Opacity && DrawnAlpha == Opacity && Frame.Current(GetWorld()) && IsInViewport();
}

int32 UTimeSkipWidget::NativePaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect& Clip,
    FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Frame = {};
    const auto View = FRevisitViewport::Capture(GetWorld());
    const FVector2D Area(Geometry.GetLocalSize());
    Panel(Geometry,Elements,++Layer,FVector2D::ZeroVector,Area,FLinearColor(0.f,0.f,0.f,Alpha));
    const FString Time(TEXT("三十年后"));
    const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 32);
    const FVector2D Size(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Time,Font));
    Letter(Geometry,Elements,++Layer,(Area-Size)*.5,Size,Time,Font,FLinearColor(.95f,.92f,.84f,Alpha));
    if (bParentEnabled && Style.GetColorAndOpacityTint().A >= 1.f && View.Accepts(Geometry,Clip,Elements) &&
        Size.X < Area.X && Size.Y < Area.Y)
    {
        DrawnAlpha = Alpha;
        Frame = {View,GFrameCounter,FPlatformTime::Seconds()};
    }
    return Layer;
}

TSharedRef<SWidget> URevisitDialogueWidget::RebuildWidget() { return SNew(SBox); }

void URevisitDialogueWidget::SetLine(const FRevisitLine& Line, bool bDialogueCard)
{
    CachedLayout.Reset();
    Body = Line.Body;
    Speaker = Line.Speaker;
    bCard = bDialogueCard;
    Frame = {};
    Moment.reset();
    ForceVolatile(true);
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

bool URevisitDialogueWidget::CanFit(const FRevisitLine& Line, const FRevisitViewport& View, bool bDialogueCard)
{
    if (!View.Viewport || View.Scale <= 0.f) return false;
    FRevisitTextLayout Layout;
    return LayoutLine(Line.Speaker, Line.Body.ToString(), FVector2D(View.Size)/View.Scale, bDialogueCard, Layout);
}

bool URevisitDialogueWidget::HasPainted() const
{
    return Frame.Current(GetWorld()) && IsInViewport() && Moment.has_value();
}

int32 URevisitDialogueWidget::NativePaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect& Clip,
    FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Frame = {};
    Moment.reset();
    const auto View = FRevisitViewport::Capture(GetWorld());
    if (!bParentEnabled || Style.GetColorAndOpacityTint().A < 1.f || !View.Accepts(Geometry,Clip,Elements)) return Layer;
    const FVector2D Area(Geometry.GetLocalSize());
    if (!CachedLayout || CachedLayout->Area != Area)
    {
        auto Fresh = MakeShared<FRevisitTextLayout>();
        if (!LayoutLine(Speaker, Body.ToString(), Area, bCard, *Fresh)) return Layer;
        CachedLayout = MoveTemp(Fresh);
    }
    const auto& Layout = *CachedLayout;
    const FLinearColor Accent = bCard ? FLinearColor(.54f,.89f,.91f) : FLinearColor(1.f,.77f,.43f);
    Panel(Geometry,Elements,++Layer,Layout.Position,Layout.Size,FLinearColor(.009f,.017f,.028f,.94f));
    if (bCard) Panel(Geometry,Elements,++Layer,Layout.Position,FVector2D(3.,Layout.Size.Y),Accent);
    FVector2D At = Layout.Position + FVector2D(20.,12.);
    const FVector2D RowSize(Layout.Size.X-40.,Layout.Row);
    Letter(Geometry,Elements,++Layer,At,RowSize,Speaker,Layout.Font,Accent);
    for (const auto& Row : Layout.Rows)
    {
        At.Y += Layout.Row;
        Letter(Geometry,Elements,++Layer,At,RowSize,Row,Layout.Font,FLinearColor::White);
    }
    if (const auto* Host = GetGameInstance()->GetSubsystem<UExperimentSubsystem>())
        Moment = Host->SampleBranchClock();
    Frame = {View,GFrameCounter,FPlatformTime::Seconds()};
    return Layer;
}
