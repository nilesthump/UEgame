#pragma once
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "UI/Revisit/RevisitWidgets.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

// Observe the same viewport the real transition requires. Never request focus,
// inject paint receipts, or extend a test deadline when the view is unavailable.
struct FRescueTransitionTrace
{
    int32 Samples{},Focused{},Active{},Eligible{},Started{};
    bool bReported{};

    void Observe(UWorld& World,uint64 EnvironmentToken)
    {
        auto* View=World.GetGameViewport();
        ++Samples;
        if (View && View->Viewport && View->Viewport->HasFocus()) ++Focused;
        if (View && View->GetWindow() && View->GetWindow()->IsActive()) ++Active;
        if (FRevisitViewport::Capture(&World).Viewport) ++Eligible;
        if (EnvironmentToken) ++Started;
    }

    void Report(FAutomationTestBase& Test)
    {
        if (bReported || !Samples) return;
        bReported=true;
        Test.AddInfo(FString::Printf(TEXT("Time skip observations=%d focused=%d active=%d eligibleViewport=%d settlementToken=%d"),
            Samples,Focused,Active,Eligible,Started));
    }
};
