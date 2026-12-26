#pragma once
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "CoreMinimal.h"

class AExperimentPlayerController;
struct FInputKeyEventArgs;

// Synchronous game-thread observations. Only the raw callback owns the
// event reference and the diagnostic sequence never enters gameplay.
struct FPlayerAxisTrace
{
    enum class EPoint : uint8 { Raw, MoveAxis, MoveApplied, MouseLookApplied, MoveStick, LookStick, Interrupted, MapZoom, MapRotate };
    EPoint Point;
    uint64 Epoch{};
    uint64 Entered{};
    FVector2D Value{};
    const FInputKeyEventArgs* Raw{};
    uint64 Id{};
    DECLARE_MULTICAST_DELEGATE_TwoParams(FObserver,AExperimentPlayerController&,const FPlayerAxisTrace&);
    static FObserver& Observed();
};
#endif
