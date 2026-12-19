#pragma once

#include "Blueprint/UserWidget.h"
#include "experiment/Revisit/RevisitRules.h"
#include "RevisitWidgets.generated.h"

class FViewport;
class SWindow;
struct FRevisitLine;
struct FRevisitTextLayout;

struct FRevisitViewport
{
    const FViewport* Viewport{};
    const SWindow* Window{};
    void* Handle{};
    FIntPoint Size{};
    float Scale{};
    bool operator==(const FRevisitViewport&) const = default;
    static FRevisitViewport Capture(UWorld* World);
    bool Accepts(const FGeometry& Geometry, const FSlateRect& Clip, const FSlateWindowElementList& Elements) const;
};

struct FRevisitFrame
{
    FRevisitViewport Target;
    uint64 Serial{};
    double DrawnAt{};
    bool Current(UWorld* World) const;
};

UCLASS()
class UTimeSkipWidget final : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetFade(float Opacity);
    bool HasPainted(float Opacity) const;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
private:
    float Alpha{};
    mutable float DrawnAlpha{};
    mutable FRevisitFrame Frame;
};

UCLASS()
class URevisitDialogueWidget final : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetLine(const FRevisitLine& Line, bool bDialogueCard);
    static bool CanFit(const FRevisitLine& Line, const FRevisitViewport& View, bool bDialogueCard);
    bool HasPainted() const;
    const FRevisitFrame& GetFrame() const { return Frame; }
    const std::optional<experiment::ExperimentMoment>& LastMoment() const { return Moment; }
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
private:
    FText Body;
    FString Speaker;
    bool bCard{};
    mutable FRevisitFrame Frame;
    mutable std::optional<experiment::ExperimentMoment> Moment;
    mutable TSharedPtr<FRevisitTextLayout> CachedLayout;
};
