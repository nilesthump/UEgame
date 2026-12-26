#pragma once
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "World/Player/PlayerCombatInput.h"
#include "InputCoreTypes.h"

class AExperimentPlayerController;

// Game-thread signal from an accepted edge. Applied means a changed aim or a
// pending request. Only CombatWorld can confirm creation and settlement.
struct FCombatInputTrace
{
    experiment::diagnostics::InputKey Input;
    EPlayerAttack Attack{};
    FKey Button;
    bool bPressed{};
    uint64 Received{},Entered{},Applied{},ViewRevision{};

    DECLARE_MULTICAST_DELEGATE_TwoParams(FObserver,AExperimentPlayerController&,const FCombatInputTrace&);
    static FObserver& Observed()
    {
        static FObserver Observer;
        return Observer;
    }
};
#endif
