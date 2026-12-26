#pragma once
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "CoreMinimal.h"

class SWindow;
class USphericalMinimapComponent;
class USphericalMinimapWidget;

// Observe the component and its actual Slate image on the game thread.
// A capture request and a painted image are separate from presentation.
struct FMapPresentationTrace
{
    enum class EPoint : uint8 { Zoomed, Rotated, Captured };
    EPoint Point;
    FQuat Orientation;
    float Distance;
    double Delta{};

    DECLARE_MULTICAST_DELEGATE_TwoParams(FObserver,const USphericalMinimapComponent&,const FMapPresentationTrace&);
    DECLARE_MULTICAST_DELEGATE_FourParams(FPaint,const USphericalMinimapWidget&,const UObject*,const SWindow*,FIntRect);
    static FObserver& Observed() { static FObserver Observer; return Observer; }
    static FPaint& Painted() { static FPaint Paint; return Paint; }
};
#endif
