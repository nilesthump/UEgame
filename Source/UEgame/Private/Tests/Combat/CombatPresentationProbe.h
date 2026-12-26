#pragma once
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "World/Player/PlayerCombatInput.h"

class AExperimentPlayerController;
class FAutomationTestBase;

// One press or release. Arm before the viewport event, after the baseline
// draw. The host owns input correlation, camera/window checks and Present.
class FCombatPresentationProbe final
{
    struct FState;
    // LaunchLoad is diagnostic only. Single-rock and lighter samples are retained.
    struct FLaunchLoad;
    TUniquePtr<FState> State;
public:
    FCombatPresentationProbe(AExperimentPlayerController& PC,EPlayerAttack Attack,bool bAimPress,uint64 Received);
    ~FCombatPresentationProbe();
    static FIntRect Region(EPlayerAttack Attack,bool bAimPress,FIntPoint Size);
    void OnDrawn(const experiment::diagnostics::InputKey& Input,const FPlayerAimFrame& Aim,const TCHAR*& Failure);
    bool Record(FAutomationTestBase& Test,int32 Sample) const;
};
#endif
