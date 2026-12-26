#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Revisit/RevisitTestPlayer.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"

namespace RevisitTest
{
// Observe the pending speaker even when focus loss clears the current line.
// Fresh paints use the widget's actual frame serial, never inferred read time.
struct FTownSpeakerTrace
{
    int32 Samples{},Focused{},Active{},Eligible{},Playable{},Segments{},Changes{},Fallbacks{},Paints{};
    int32 Mode{-1},Streak{},Longest{};
    uint64 LastFrame{},Generation{},LastEligible{};
    int32 EligibleStreak{},LongestEligible{};
    TWeakObjectPtr<URevisitDialogueWidget> Widget;

    void Observe(AExperimentWorldDirector& D,AExperimentPlayerController& PC,experiment::RevisitSlot Slot,bool bPlayable)
    {
        auto* World=D.GetWorld();
        auto* View=World->GetGameViewport();
        ++Samples;
        if (View && View->Viewport && View->Viewport->HasFocus()) ++Focused;
        if (View && View->GetWindow() && View->GetWindow()->IsActive()) ++Active;
        if (FRevisitViewport::Capture(World).Viewport)
        {
            ++Eligible;
            EligibleStreak=LastEligible+1==GFrameCounter ? EligibleStreak+1 : 1;
            LastEligible=GFrameCounter;
            LongestEligible=FMath::Max(LongestEligible,EligibleStreak);
        }
        if (bPlayable) ++Playable;
        const auto* Line=D.GetNarrative() ? D.GetNarrative()->CurrentSegment() : nullptr;
        if (!Line || Line->slot!=Slot || !D.GetPresentation() || !D.GetPresentation()->HasSegment()) return;
        ++Segments;
        if (Generation!=Line->media.key.playbackGeneration)
        {
            Generation=Line->media.key.playbackGeneration;
            Mode=int32(Line->media.mode);
            ++Changes;
            if (Line->media.mode==experiment::media::DeliveryMode::TextFallback) ++Fallbacks;
            Widget.Reset();
            Streak=0;
        }
        if (!Widget.IsValid() || !Widget->IsInViewport())
        {
            Streak=0;
            Widget.Reset();
            for (TObjectIterator<URevisitDialogueWidget> It;It;++It)
                if (It->GetOwningPlayer()==&PC && It->IsInViewport())
                {
                    if (Widget.IsValid()) { Widget.Reset(); return; }
                    Widget=*It;
                }
        }
        if (!Widget.IsValid() || Widget->GetFrame().Serial!=GFrameCounter || !Widget->HasPainted() ||
            LastFrame==GFrameCounter) return;
        ++Paints;
        Streak=LastFrame+1==GFrameCounter ? Streak+1 : 1;
        LastFrame=GFrameCounter;
        Longest=FMath::Max(Longest,Streak);
    }

    void Report(FAutomationTestBase& Test,const TCHAR* Speaker,bool bSeen,bool bDelivered) const
    {
        Test.AddInfo(FString::Printf(TEXT("Town %s seen=%d delivered=%d samples=%d focused=%d active=%d ")
            TEXT("eligibleViewport=%d longestEligibleFrames=%d playable=%d segmentSamples=%d jobs=%d lastGeneration=%llu lastMode=%d ")
            TEXT("fallbackJobs=%d freshPaints=%d longestPaintFrames=%d"),
            Speaker,int32(bSeen),int32(bDelivered),Samples,Focused,Active,Eligible,LongestEligible,Playable,Segments,Changes,
            Generation,Mode,Fallbacks,Paints,Longest));
    }
};
}
#endif
