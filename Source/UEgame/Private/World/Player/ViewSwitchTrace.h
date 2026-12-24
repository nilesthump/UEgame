#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "CoreMinimal.h"
#include "Contracts/InputFeedback.h"

class AExperimentPlayerController;

// Game-thread observer. Only an accepted first press can notify it.
struct FViewSwitchTrace
{
    experiment::diagnostics::InputKey Input;
    uint64 Received{},Entered{},Applied{},ViewRevision{};
    DECLARE_MULTICAST_DELEGATE_TwoParams(FObserver,AExperimentPlayerController&,const FViewSwitchTrace&);
    static FObserver& Observed();
};
#endif
