#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "World/Player/ViewSwitchTrace.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Performance/LatencyMarkerModule.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FViewPresentationCheck,"UEgame.B05.World.ViewPresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
// The RHI timestamps delimit a Present call, never the actual display time.
// Report all attempts, including ambiguous intervals, for external matching.
struct FPresentBracket
{
    uint64 Begin{},End{};
    int32 Starts{},Ends{};
};

class FViewPresentMarkers final : public ILatencyMarkerModule
{
    FCriticalSection Lock;
    uint64 Wanted{};
    FPresentBracket Bracket;
public:
    // The RHI can retain a pointer from its feature snapshot after the game
    // thread unregisters it. Keep that target alive for the module lifetime.
    static FViewPresentMarkers& Instance()
    {
        static FViewPresentMarkers Value;
        return Value;
    }
    void Watch(uint64 Frame)
    {
        FScopeLock Guard(&Lock);
        Wanted=Frame;
        Bracket={};
    }
    FPresentBracket Read()
    {
        FScopeLock Guard(&Lock);
        return Bracket;
    }
    void SetPresentLatencyMarkerStart(uint64 Frame) override
    {
        FScopeLock Guard(&Lock);
        if (Frame==Wanted) { ++Bracket.Starts; Bracket.Begin=FPlatformTime::Cycles64(); }
    }
    void SetPresentLatencyMarkerEnd(uint64 Frame) override
    {
        const auto Now=FPlatformTime::Cycles64();
        FScopeLock Guard(&Lock);
        if (Frame==Wanted) { ++Bracket.Ends; Bracket.End=Now; }
    }
    void Initialize() override {}
    void SetEnabled(bool) override {}
    bool GetEnabled() override { return false; }
    bool GetAvailable() override { return false; }
    void SetFlashIndicatorEnabled(bool) override {}
    bool GetFlashIndicatorEnabled() override { return false; }
    void SetInputSampleLatencyMarker(uint64) override {}
    void SetSimulationLatencyMarkerStart(uint64) override {}
    void SetSimulationLatencyMarkerEnd(uint64) override {}
    void SetRenderSubmitLatencyMarkerStart(uint64) override {}
    void SetRenderSubmitLatencyMarkerEnd(uint64) override {}
    void SetFlashIndicatorLatencyMarker(uint64) override {}
    void SetCustomLatencyMarker(uint32,uint64) override {}
    float GetTotalLatencyInMs() override { return 0; }
    float GetGameLatencyInMs() override { return 0; }
    float GetRenderLatencyInMs() override { return 0; }
    float GetSimulationLatencyInMs() override { return 0; }
    float GetRenderSubmitLatencyInMs() override { return 0; }
    float GetPresentLatencyInMs() override { return 0; }
    float GetDriverLatencyInMs() override { return 0; }
    float GetOSRenderQueueLatencyInMs() override { return 0; }
    float GetGPURenderLatencyInMs() override { return 0; }
    float GetRenderSubmitOffsetFromFrameStartInMs() override { return 0; }
    float GetPresentOffsetFromFrameStartInMs() override { return 0; }
    float GetDriverOffsetFromFrameStartInMs() override { return 0; }
    float GetOSRenderQueueOffsetFromFrameStartInMs() override { return 0; }
    float GetGPURenderOffsetFromFrameStartInMs() override { return 0; }
};

class FObserveViewSwitch final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    FViewPresentMarkers& Markers=FViewPresentMarkers::Instance();
    FViewSwitchTrace Trace;
    FPlayerAimFrame Previous;
    uint64 Sent{},LastInput{},Frame{},Drawn{},NextFrame{};
    int32 Count{},Notifications{};
    const double Deadline=FPlatformTime::Seconds()+40.;

    void Applied(AExperimentPlayerController& PC,const FViewSwitchTrace& Value)
    {
        if (!Sent || Player.Get()!=&PC) return;
        ++Notifications;
        Trace=Value;
    }
    void OnDrawn()
    {
        if (!Sent || !Notifications || Frame || !Player.IsValid()) return;
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(Player->PlayerCameraManager);
        const auto* Local=Player->GetLocalPlayer();
        if (!Local || !Camera || !Camera->GetFinalAim()) return;
        const auto& Aim=*Camera->GetFinalAim();
        if (Aim.GameFrame!=GFrameCounter || Aim.ViewRevision!=Trace.ViewRevision ||
            Aim.Binding!=Previous.Binding || Aim.bFirstPerson==Previous.bFirstPerson ||
            !Local->LastViewLocation.Equals(Aim.Origin,.1) || Aim.Origin.Equals(Previous.Origin,1.)) return;
        Frame=GFrameCounter;
        Drawn=FPlatformTime::Cycles64();
        Markers.Watch(Frame);
    }
    void Record(const FPresentBracket& Pair)
    {
        const auto& Key=Trace.Input;
        Test.AddInfo(FString::Printf(TEXT("ViewProbe Sample=%d PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
            TEXT("Sent=%llu Received=%llu Entered=%llu Applied=%llu Revision=%llu Frame=%llu Drawn=%llu ")
            TEXT("BeginQpc=%llu EndQpc=%llu Starts=%d Ends=%d Notifications=%d"),
            Count+1,FPlatformProcess::GetCurrentProcessId(),Key.run,Key.recoveryGeneration,Key.controlEpoch,Key.inputId,
            Sent,Trace.Received,Trace.Entered,Trace.Applied,Trace.ViewRevision,Frame,Drawn,
            Pair.Begin,Pair.End,Pair.Starts,Pair.Ends,Notifications));
    }
public:
    FObserveViewSwitch(FAutomationTestBase& In,AExperimentPlayerController& PC,UGameViewportClient& View)
        :Test(In),Player(&PC),Viewport(&View),NextFrame(GFrameCounter+12)
    {
        Markers.Watch(0);
        IModularFeatures::Get().RegisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
        FViewSwitchTrace::Observed().AddRaw(this,&FObserveViewSwitch::Applied);
        View.OnDrawn().AddRaw(this,&FObserveViewSwitch::OnDrawn);
    }
    ~FObserveViewSwitch()
    {
        if (Viewport.IsValid()) Viewport->OnDrawn().RemoveAll(this);
        FViewSwitchTrace::Observed().RemoveAll(this);
        IModularFeatures::Get().UnregisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
    }
    bool Update() override
    {
        auto* PC=Player.Get();
        auto* View=Viewport.Get();
        if (!PC || !View || !View->Viewport || FPlatformTime::Seconds()>Deadline)
        {
            if (Sent) Record(Markers.Read());
            Test.AddError(TEXT("Missing viewport, changed camera draw or RHI bracket"));
            return true;
        }
        if (Sent)
        {
            if (!Frame || GFrameCounter<Frame+6) return false;
            const auto Pair=Markers.Read();
            if (!Pair.End) return false;
            Record(Pair);
            const auto& Key=Trace.Input;
            Test.TestTrue(TEXT("One accepted input, changed local view and one ordered RHI interval"),
                Notifications==1 && Key.inputId>LastInput && Key.run==Previous.Binding.Run &&
                Key.recoveryGeneration==Previous.Binding.RecoveryGeneration &&
                Trace.ViewRevision==Previous.ViewRevision+1 && Trace.Received>=Sent &&
                Trace.Entered>=Trace.Received && Trace.Applied>=Trace.Entered && Drawn>=Trace.Applied &&
                Pair.Starts==1 && Pair.Ends==1 && Pair.Begin>=Drawn && Pair.End>=Pair.Begin);
            LastInput=Key.inputId;
            Sent=0;
            NextFrame=GFrameCounter+6;
            if (++Count==6)
            {
                Test.AddInfo(TEXT("Six simulated camera inputs. Actual display and latency require separate observations."));
                return true;
            }
        }
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        const auto* Hero=Cast<AExperimentCharacter>(PC->GetPawn());
        if (GFrameCounter<NextFrame || !PC->HasGameplayControl() || !Hero || !Hero->CanPlay() ||
            !Hero->PlayerMovement()->IsMotionGrounded() || !Camera || !Camera->GetFinalAim()) return false;
        Previous=*Camera->GetFinalAim();
        Trace={};
        Frame=Drawn=0;
        Notifications=0;
        Markers.Watch(0);
        Sent=FPlatformTime::Cycles64();
        for (bool Down:{true,false})
            View->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::V,Down ? IE_Pressed : IE_Released,
                Down ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,View->Viewport));
        return false;
    }
};
}

bool FViewPresentationCheck::RunTest(const FString&)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || !World->IsGameWorld() || !World->GetGameViewport()) continue;
        if (auto* PC=Cast<AExperimentPlayerController>(World->GetFirstPlayerController()))
        {
            ADD_LATENT_AUTOMATION_COMMAND(FObserveViewSwitch(*this,*PC,*World->GetGameViewport()));
            return true;
        }
    }
    AddError(TEXT("Requires the game viewport"));
    return false;
}
#endif
