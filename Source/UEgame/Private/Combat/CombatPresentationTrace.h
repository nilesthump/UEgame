#pragma once
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "World/Player/PlayerCombatInput.h"
#include "experiment/Combat/CombatRules.h"

class UExperimentCombatWorldComponent;

// Game-thread observation only. Intent and actor references are borrowed for
// this callback. The enclosing combat step can still fail after creation.
struct FCombatPresentationTrace
{
    enum class EStage : uint8 { Queued, Created, Settled };
    EStage Stage;
    uint64 Cycles{};
    const FPlayerAttackIntent* Intent{};
    uint64 Step{}, Entered{};
    experiment::CombatActionKey Action{};
    AActor* Actor{};
    uint64 Entity{};
    bool bCommitted{};

    DECLARE_MULTICAST_DELEGATE_TwoParams(FObserver,UExperimentCombatWorldComponent&,const FCombatPresentationTrace&);
    static FObserver& Observed()
    {
        static FObserver Observer;
        return Observer;
    }
};
#endif
