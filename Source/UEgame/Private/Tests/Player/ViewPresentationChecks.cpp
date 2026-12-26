#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "GameFramework/PlayerInput.h"
#include "World/Player/ViewSwitchTrace.h"
#include "World/Player/CombatInputTrace.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "Combat/CombatDataMapper.h"
#include "Combat/CombatPresentationTrace.h"
#include "Combat/ExperimentProjectile.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "EngineUtils.h"
#include "UObject/UObjectIterator.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeMotionComponent.h"
#include "World/Trees/TreeWorldComponent.h"
#include "Combat/ExperimentWeapon.h"
#include "Tests/Combat/CombatPresentationProbe.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Tests/Player/ViewPixelCapture.h"
#include "World/Player/PlayerAxisTrace.h"
#include "World/Spherical/MapPresentationTrace.h"
#include "World/Spherical/SphericalMinimapComponent.h"
#include "UI/Spherical/SphericalMinimapWidget.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "InputKeyEventArgs.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/AutomationTest.h"
#include "Performance/LatencyMarkerModule.h"

bool QueueMagicRescueVictory(FAutomationTestBase&,AExperimentWorldDirector&);

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRainPresentationCheck,"UEgame.B05.World.RainPresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreePresentationCheck,"UEgame.B05.World.TreePresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSavePresentationCheck,"UEgame.B05.World.SavePresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FViewPresentationCheck,"UEgame.B05.World.ViewPresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTurnPresentationCheck,"UEgame.B05.World.TurnPresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMovePresentationCheck,"UEgame.B05.World.MovePresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlashPresentationCheck,"UEgame.B05.World.SlashPresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAimPresentationCheck,"UEgame.B05.World.AimPresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLaunchPresentationCheck,"UEgame.B05.World.LaunchPresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZoomPresentationCheck,"UEgame.B05.World.ZoomPresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRotatePresentationCheck,"UEgame.B05.World.RotatePresentation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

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

// The viewport can populate its view cache even when it skips world rendering.
bool CanRenderWorld(const UGameViewportClient& View)
{
    if (!View.Viewport || View.bDisableWorldRendering || !View.EngineShowFlags.Rendering ||
        !FViewport::IsGameRenderingEnabled() || !FSlateApplication::IsInitialized()) return false;
    const auto Size=View.Viewport->GetSizeXY();
    const auto Platform=FSlateApplication::Get().GetPlatformApplication();
    return Size.X>0 && Size.Y>0 && Platform && Platform->IsAllowedToRender();
}

// Restrict all probes to the sole regular game window and its one local view.
bool SingleView(UGameViewportClient& View,const AExperimentPlayerController& PC,const FPlayerAimFrame& Aim,
    const TWeakPtr<SWindow>& Window,FViewport* Surface)
{
    const auto Target=Window.Pin();
    const auto* World=PC.GetWorld();
    const auto* Instance=PC.GetGameInstance();
    const auto* Local=PC.GetLocalPlayer();
    if (!CanRenderWorld(View) || !World || World->WorldType!=EWorldType::Game || World->GetGameViewport()!=&View ||
        !Instance || Instance->GetNumLocalPlayers()!=1 || !Local || Instance->GetLocalPlayers()[0]!=Local ||
        !Surface || View.Viewport!=Surface || !GEngine || GEngine->IsStereoscopic3D(Surface) ||
        !Target || View.GetWindow()!=Target || !Target->GetNativeWindow() ||
        !Target->IsVisible() || Target->IsWindowMinimized() || !Target->IsRegularWindow() ||
        World->CachedViewInfoRenderedLastFrame.Num()!=1 || Aim.GameFrame!=GFrameCounter ||
        !Local->LastViewLocation.Equals(Aim.Origin,.01)) return false;
    int32 MainWindows=0;
    for (const auto& Candidate:FSlateApplication::Get().GetTopLevelWindows())
        if (Candidate->IsRegularWindow() && Candidate->IsVisible() && !Candidate->IsWindowMinimized())
        {
            if (&Candidate.Get()!=Target.Get()) return false;
            ++MainWindows;
        }
    const auto& Cached=World->CachedViewInfoRenderedLastFrame[0];
    return MainWindows==1 && Cached.ViewToWorld.GetOrigin().Equals(Aim.Origin,.01) &&
        Cached.ViewMatrix.GetColumn(2).Equals(Aim.Direction,1.e-6);
}

// Sample focus once at the changed draw. Slate may retain the last active
// window after this application loses foreground activation.
bool IsProbeWindowActive(const TWeakPtr<SWindow>& Window)
{
    const auto Target=Window.Pin();
    const auto& Slate=FSlateApplication::Get();
    return Target && Slate.IsActive() && Slate.GetActiveTopLevelWindow()==Target;
}

class FObserveViewSwitch final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    FViewPresentMarkers& Markers=FViewPresentMarkers::Instance();
    FViewSwitchTrace Trace;
    FPlayerAimFrame Previous;
    TWeakPtr<SWindow> Window;
    FViewport* const Surface;
    bool bActiveAtDraw{};
    FViewPixelCapture Pixels;
    const TCHAR* Failure=nullptr;
    uint64 Sent{},Expected{},LastInput{},Frame{},Drawn{},NextFrame{};
    int32 Count{},Notifications{};
    const double Deadline=FPlatformTime::Seconds()+40.;

    void Applied(AExperimentPlayerController& PC,const FViewSwitchTrace& Value)
    {
        if (!Sent || Player.Get()!=&PC) return;
        ++Notifications;
        Trace=Value;
        if (!Expected || Trace.Received!=Expected || Notifications!=1)
            Failure=TEXT("The view switch did not match the simulated V press");
    }
    void OnDrawn()
    {
        if (Failure || (Sent ? Frame!=0 : !Pixels.WantsBaseline())) return;
        const auto* PC=Player.Get();
        auto* View=Viewport.Get();
        const auto* Camera=PC ? Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager) : nullptr;
        if (!View || !Camera || !Camera->GetFinalAim() ||
            !SingleView(*View,*PC,*Camera->GetFinalAim(),Window,Surface))
        {
            Failure=TEXT("Missing or ambiguous rendered view during the switch");
            return;
        }
        if (!Sent)
        {
            Pixels.OnDrawn(*View,false,Failure);
            return;
        }
        const auto& Aim=*Camera->GetFinalAim();
        if (!Notifications) return;
        if (Aim.ViewRevision!=Trace.ViewRevision || Aim.Binding!=Previous.Binding ||
            Aim.bFirstPerson==Previous.bFirstPerson || Aim.Origin.Equals(Previous.Origin,1.))
        {
            Failure=TEXT("The first rendered view after the accepted switch is inconsistent");
            return;
        }
        Frame=GFrameCounter;
        Drawn=FPlatformTime::Cycles64();
        bActiveAtDraw=IsProbeWindowActive(Window);
        Markers.Watch(Frame);
        Pixels.OnDrawn(*View,true,Failure);
    }
    void Record(const FPresentBracket& Pair)
    {
        const auto& Key=Trace.Input;
        Test.AddInfo(FString::Printf(TEXT("ViewProbe Sample=%d PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
            TEXT("Sent=%llu Received=%llu Entered=%llu Applied=%llu Revision=%llu Frame=%llu Drawn=%llu ")
            TEXT("BeginQpc=%llu EndQpc=%llu Starts=%d Ends=%d Notifications=%d Expected=%llu Active=%d"),
            Count+1,FPlatformProcess::GetCurrentProcessId(),Key.run,Key.recoveryGeneration,Key.controlEpoch,Key.inputId,
            Sent,Trace.Received,Trace.Entered,Trace.Applied,Trace.ViewRevision,Frame,Drawn,
            Pair.Begin,Pair.End,Pair.Starts,Pair.Ends,Notifications,Expected,bActiveAtDraw ? 1 : 0));
    }
public:
    FObserveViewSwitch(FAutomationTestBase& In,AExperimentPlayerController& PC,UGameViewportClient& View)
        :Test(In),Player(&PC),Viewport(&View),Window(View.GetWindow()),Surface(View.Viewport),
         NextFrame(GFrameCounter+12)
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
        if (Failure || !PC || !View || !Surface || View->Viewport!=Surface || !Window.IsValid() ||
            (Sent && !Frame && !CanRenderWorld(*View)) || FPlatformTime::Seconds()>Deadline)
        {
            if (Sent) Record(Markers.Read());
            Test.AddError(Failure ? Failure : TEXT("Missing viewport, changed camera draw or RHI bracket"));
            return true;
        }
        if (Sent)
        {
            if (!Frame || GFrameCounter<Frame+6) return false;
            const auto Pair=Markers.Read();
            if (!Pair.End || Pixels.Pending()) return false;
            Record(Pair);
            const auto& Key=Trace.Input;
            if (!Test.TestTrue(TEXT("One accepted input, changed local view and one ordered RHI interval"),
                Notifications==1 && Key.inputId>LastInput && Key.run==Previous.Binding.Run &&
                Key.recoveryGeneration==Previous.Binding.RecoveryGeneration &&
                Trace.ViewRevision==Previous.ViewRevision+1 && Trace.Received==Expected && Expected>=Sent &&
                Trace.Entered>=Trace.Received && Trace.Applied>=Trace.Entered && Drawn>=Trace.Applied &&
                Pair.Starts==1 && Pair.Ends==1 && Pair.Begin>=Drawn && Pair.End>=Pair.Begin)) return true;
            if (!Pixels.Record(Test,Count+1,Key.inputId,Frame)) return true;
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
        if (GFrameCounter<NextFrame || !CanRenderWorld(*View) || !PC->HasGameplayControl() || !Hero || !Hero->CanPlay() ||
            !Hero->PlayerMovement()->IsMotionGrounded() || !Camera || !Camera->GetFinalAim()) return false;
        if (!Pixels.BeforeInput(Camera->GetFinalAim()->GameFrame,Failure)) return false;
        Previous=*Camera->GetFinalAim();
        Trace={};
        Frame=Drawn=0;
        Notifications=0;
        Markers.Watch(0);
        bActiveAtDraw=false;
        Sent=FPlatformTime::Cycles64();
        for (bool Down:{true,false})
        {
            auto Event=FInputKeyEventArgs::CreateSimulated(EKeys::V,Down ? IE_Pressed : IE_Released,
                Down ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,Surface);
            if (Down) Expected=Event.EventTimestamp;
            View->InputKey(Event);
        }
        return false;
    }
};

class FObserveFirstPersonAxis final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakPtr<SWindow> Window;
    FViewport* const Surface;
    const bool bMove;
    const double Deadline=FPlatformTime::Seconds()+45.;
    FViewPresentMarkers& Markers=FViewPresentMarkers::Instance();
    FPlayerAimFrame Last{},Previous{};
    FVector PreviousPosition{},Heading{},Up{};
    experiment::diagnostics::InputKey Key{};
    uint64 Sent{},Expected{},Received{},Entered{},Applied{},Frame{},Drawn{},InputFrame{},AppliedFrame{},Serial{};
    uint64 EnteredFrame{},Delta{},LastInput{},LastControl{},NextFrame{};
    int32 Count{},Stable{},Notifications{};
    bool bHeld{},bRequestedFirst{};
    bool bActiveAtDraw{};
    FViewPixelCapture Pixels;
    const TCHAR* Failure=nullptr;

    float Amount() const { return bMove ? 1.f : (Count%2 ? -40.f : 40.f); }

    void SendKey(FKey Button,bool bPress)
    {
        auto* View=Viewport.Get();
        if (!View || View->Viewport!=Surface) return;
        View->InputKey(FInputKeyEventArgs::CreateSimulated(Button,bPress ? IE_Pressed : IE_Released,
            bPress ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,Surface));
    }

    void Release()
    {
        if (!bHeld) return;
        bHeld=false;
        SendKey(EKeys::W,false);
    }

    void Observe(AExperimentPlayerController& PC,const FPlayerAxisTrace& Signal)
    {
        if (!Sent || Frame || Failure || Player.Get()!=&PC) return;
        using Point=FPlayerAxisTrace::EPoint;
        if (Signal.Point==Point::Raw)
        {
            const auto& Event=*Signal.Raw;
            // No pairing by nearest timestamp. Reject another non-neutral
            // source or a different device before the first changed draw.
            if (Received || !Event.IsSimulatedInput() || Event.EventTimestamp!=Expected ||
                Event.Viewport!=Surface || Event.InputDevice!=FInputDeviceId::CreateFromInternalId(0) ||
                Event.Key!=(bMove ? EKeys::W : EKeys::MouseX) ||
                Event.Event!=(bMove ? IE_Pressed : IE_Axis) || Event.AmountDepressed!=Amount())
            {
                Failure=TEXT("Mixed or foreign input before the first changed draw");
                return;
            }
            Received=Event.EventTimestamp;
            InputFrame=GFrameCounter;
            Key={Previous.Binding.Run,Previous.Binding.RecoveryGeneration,Signal.Epoch,Signal.Id};
            return;
        }
        if (!Received || Signal.Epoch!=Key.controlEpoch || Signal.Point==Point::Interrupted)
        {
            Failure=TEXT("No matching raw input or interrupted control epoch");
            return;
        }
        if (Signal.Point==Point::MoveStick || Signal.Point==Point::LookStick)
        {
            Failure=TEXT("Gamepad motion interfered with the keyboard or mouse sample");
            return;
        }
        if (bMove)
        {
            if (Signal.Point==Point::MouseLookApplied || Signal.Value.Y<=0. || !FMath::IsNearlyZero(Signal.Value.X))
            {
                Failure=TEXT("Expected only a forward movement action");
                return;
            }
            // Triggered can repeat while W remains down. Match only the
            // first application of this single fresh physical press.
            if (Applied) return;
            if (Signal.Point==Point::MoveAxis)
            {
                if (Entered || !Signal.Entered)
                {
                    Failure=TEXT("Repeated or missing first keyboard Move entry");
                    return;
                }
                Entered=Signal.Entered;
                EnteredFrame=GFrameCounter;
                return;
            }
            if (!Entered || Signal.Point!=Point::MoveApplied || EnteredFrame!=GFrameCounter)
            {
                Failure=TEXT("The first Move application must share its keyboard action frame");
                return;
            }
        }
        else
        {
            if (Signal.Point!=Point::MouseLookApplied || Signal.Value.X*Amount()<=0. ||
                !FMath::IsNearlyZero(Signal.Value.Y) || Applied)
            {
                Failure=TEXT("Expected one signed mouse yaw action");
                return;
            }
            Entered=Signal.Entered;
            EnteredFrame=GFrameCounter;
        }
        AppliedFrame=GFrameCounter;
        Applied=FPlatformTime::Cycles64();
        ++Notifications;
    }
    void OnDrawn()
    {
        if (Failure || Frame) return;
        auto* View=Viewport.Get();
        auto* PC=Player.Get();
        const auto* Camera=PC ? Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager) : nullptr;
        const auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        if (!View || !Camera || !Hero || !Camera->GetFinalAim() || !Camera->GetFinalAim()->bFirstPerson ||
            !SingleView(*View,*PC,*Camera->GetFinalAim(),Window,Surface))
        {
            Stable=0;
            if (Sent || Pixels.WantsBaseline()) Failure=TEXT("Missing or ambiguous first-person viewport during the sample");
            return;
        }
        auto Aim=*Camera->GetFinalAim();
        const auto& Cached=PC->GetWorld()->CachedViewInfoRenderedLastFrame[0];
        Aim.Origin=Cached.ViewToWorld.GetOrigin();
        Aim.Direction=Cached.ViewMatrix.GetColumn(2);
        if (!Sent)
        {
            const bool bStill=Last.Binding==Aim.Binding && Last.ViewRevision==Aim.ViewRevision &&
                Last.GameFrame+1==Aim.GameFrame && Last.Origin.Equals(Aim.Origin,.001) &&
                Last.Direction.Equals(Aim.Direction,1.e-6) && Hero->GetVelocity().IsNearlyZero(.01) &&
                Hero->GetPendingMovementInputVector().IsNearlyZero() && Hero->PlayerMovement()->IsMotionGrounded();
            Stable=bStill ? Stable+1 : 0;
            Last=Aim;
            if (Pixels.WantsBaseline()) Pixels.OnDrawn(*View,false,Failure);
            return;
        }
        if (Aim.Binding!=Previous.Binding || Aim.ViewRevision!=Previous.ViewRevision ||
            Aim.ViewSerial<=Previous.ViewSerial || Aim.GameFrame<=Previous.GameFrame)
        {
            Failure=TEXT("Changed camera binding or stale first-person draw");
            return;
        }
        const FVector Shift=Aim.Origin-Previous.Origin;
        const FVector Travel=Hero->GetActorLocation()-PreviousPosition;
        const auto Direction=FVector::VectorPlaneProject(Aim.Direction,Up).GetSafeNormal();
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(
            FVector::DotProduct(FVector::CrossProduct(Heading,Direction),Up),FVector::DotProduct(Heading,Direction)));
        if (bMove)
        {
            const double Forward=FVector::DotProduct(Shift,Heading);
            if (Shift.IsNearlyZero(.0001) && FMath::Abs(Yaw)<.0001) return;
            if (Forward<=0. || FVector::DotProduct(Travel,Heading)<=0. || FMath::Abs(Yaw)>.01 ||
                FMath::Abs(FVector::DotProduct(Shift,FVector::CrossProduct(Up,Heading)))>.01)
            {
                Failure=TEXT("The initial view change is not the forward step");
                return;
            }
            Delta=FMath::RoundToInt64(Forward*10000.); // centimetres to micrometres
        }
        else
        {
            if (!Shift.IsNearlyZero(.01) || !Travel.IsNearlyZero(.01))
            {
                Failure=TEXT("The player moved during the stationary yaw sample");
                return;
            }
            if (FMath::Abs(Yaw)<.0001) return;
            if (Yaw*Amount()<=0.) { Failure=TEXT("Yaw moved opposite to the accepted axis"); return; }
            Delta=FMath::RoundToInt64(FMath::Abs(Yaw)*1000000.);
        }
        if (!Applied || !Delta)
        {
            Failure=TEXT("View changed before the corresponding action");
            return;
        }
        Frame=Aim.GameFrame;
        Serial=Aim.ViewSerial;
        Drawn=FPlatformTime::Cycles64();
        bActiveAtDraw=IsProbeWindowActive(Window);
        Markers.Watch(Frame);
        Pixels.OnDrawn(*View,true,Failure);
    }

    void Record(const FPresentBracket& Pair)
    {
        Test.AddInfo(FString::Printf(TEXT("ViewProbe Sample=%d PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
            TEXT("Sent=%llu Received=%llu Entered=%llu Applied=%llu Revision=%llu Frame=%llu Drawn=%llu ")
            TEXT("BeginQpc=%llu EndQpc=%llu Starts=%d Ends=%d Notifications=%d ")
            TEXT("Kind=%d FirstPerson=%d Views=%d Windows=%d InputFrame=%llu AppliedFrame=%llu Serial=%llu Delta=%llu ")
            TEXT("Expected=%llu EnteredFrame=%llu Active=%d"),
            Count+1,FPlatformProcess::GetCurrentProcessId(),Key.run,Key.recoveryGeneration,Key.controlEpoch,Key.inputId,
            Sent,Received,Entered,Applied,Previous.ViewRevision,Frame,Drawn,Pair.Begin,Pair.End,Pair.Starts,Pair.Ends,
            Notifications,bMove ? 2 : 1,Frame ? 1 : 0,Frame ? 1 : 0,Frame ? 1 : 0,InputFrame,AppliedFrame,Serial,Delta,
            Expected,EnteredFrame,bActiveAtDraw ? 1 : 0));
    }

    void SendSample(UGameViewportClient& View,AExperimentCharacter& Hero)
    {
        Previous=Last;
        PreviousPosition=Hero.GetActorLocation();
        Up=-Hero.PlayerMovement()->GetGravityDirection();
        Heading=FVector::VectorPlaneProject(Previous.Direction,Up).GetSafeNormal();
        Key={};
        Received=Entered=Applied=Frame=Drawn=InputFrame=EnteredFrame=AppliedFrame=Serial=Delta=0;
        Notifications=Stable=0;
        Markers.Watch(0);
        bActiveAtDraw=false;
        Sent=FPlatformTime::Cycles64();
        auto Event=FInputKeyEventArgs::CreateSimulated(bMove ? EKeys::W : EKeys::MouseX,
            bMove ? IE_Pressed : IE_Axis,Amount(),bMove ? 0 : 1,FInputDeviceId::CreateFromInternalId(0),false,Surface);
        Expected=Event.EventTimestamp;
        if (bMove)
        {
            bHeld=true;
            View.InputKey(Event);
        }
        else
        {
            Event.DeltaTime=Hero.GetWorld()->GetDeltaSeconds();
            View.InputAxis(Event);
        }
        if (!Received && !Failure) Failure=TEXT("Viewport input did not reach the selected controller");
    }
public:
    FObserveFirstPersonAxis(FAutomationTestBase& In,AExperimentPlayerController& PC,UGameViewportClient& View,bool bStep)
        : Test(In),Player(&PC),Viewport(&View),Window(View.GetWindow()),Surface(View.Viewport),bMove(bStep),
          NextFrame(GFrameCounter+12)
    {
        Markers.Watch(0);
        IModularFeatures::Get().RegisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
        FPlayerAxisTrace::Observed().AddRaw(this,&FObserveFirstPersonAxis::Observe);
        View.OnDrawn().AddRaw(this,&FObserveFirstPersonAxis::OnDrawn);
    }
    ~FObserveFirstPersonAxis()
    {
        if (Viewport.IsValid()) Viewport->OnDrawn().RemoveAll(this);
        FPlayerAxisTrace::Observed().RemoveAll(this);
        Release();
        IModularFeatures::Get().UnregisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
    }

    bool Update() override
    {
        auto* PC=Player.Get();
        auto* View=Viewport.Get();
        if (Failure || !PC || !View || !Surface || View->Viewport!=Surface || !Window.IsValid() ||
            (Sent && !Frame && !CanRenderWorld(*View)) || FPlatformTime::Seconds()>Deadline)
        {
            if (Sent) Record(Markers.Read());
            Test.AddError(Failure ? Failure : TEXT("Missing stable camera, changed draw or Present interval"));
            return true;
        }
        if (Sent)
        {
            if (!Frame) return false;
            Release();
            if (GFrameCounter<Frame+6) return false;
            const auto Pair=Markers.Read();
            if (!Pair.End || Pixels.Pending()) return false;
            Record(Pair);
            if (!Test.TestTrue(TEXT("One associated input, applied movement or yaw, primary view and ordered Present interval"),
                Notifications==1 && Key.inputId>LastInput && Key.run && Key.controlEpoch &&
                (!Count || Key.controlEpoch==LastControl) && InputFrame && InputFrame<=EnteredFrame &&
                EnteredFrame==AppliedFrame && AppliedFrame<=Frame && Received==Expected && Received>=Sent && Entered>=Received &&
                Applied>=Entered && Drawn>=Applied && Pair.Starts==1 && Pair.Ends==1 &&
                Pair.Begin>=Drawn && Pair.End>=Pair.Begin)) return true;
            if (!Pixels.Record(Test,Count+1,Key.inputId,Frame)) return true;
            LastInput=Key.inputId;
            LastControl=Key.controlEpoch;
            Sent=Frame=0;
            NextFrame=GFrameCounter+6;
            if (++Count==6)
            {
                Test.AddInfo(TEXT("Six simulated inputs. Actual display and delay require external observations."));
                return true;
            }
        }
        auto* Hero=Cast<AExperimentCharacter>(PC->GetPawn());
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        if (GFrameCounter<NextFrame || !CanRenderWorld(*View) || !PC->HasGameplayControl() || !Hero || !Hero->CanPlay() ||
            !Hero->PlayerMovement()->IsMotionGrounded() || !Camera || !Camera->GetFinalAim()) return false;
        if (!Camera->GetFinalAim()->bFirstPerson)
        {
            if (!bRequestedFirst && !Count)
            {
                bRequestedFirst=true;
                SendKey(EKeys::V,true);
                SendKey(EKeys::V,false);
            }
            return false;
        }
        if (Stable<3 || Last.GameFrame+1<GFrameCounter || Last.Binding!=Hero->PlayerMovement()->GetMotionKey() ||
            Last.ViewRevision!=Camera->GetViewRevision() || !Hero->GetVelocity().IsNearlyZero(.01) ||
            !Hero->GetPendingMovementInputVector().IsNearlyZero()) return false;
        if (!Pixels.BeforeInput(Last.GameFrame,Failure)) return false;
        SendSample(*View,*Hero);
        return false;
    }
};

#include "Tests/Player/MapPresentationChecks.inl"
#include "Tests/Player/CombatPresentationChecks.inl"
#include "Tests/Player/SavePresentationChecks.inl"
#include "Tests/Player/TreePresentationChecks.inl"
#include "Tests/Player/RainPresentationChecks.inl"

bool QueueAxisProbe(FAutomationTestBase& Test,bool bMove,bool bMap=false)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        auto* View=World ? World->GetGameViewport() : nullptr;
        if (!View || World->WorldType!=EWorldType::Game || !View->Viewport || !View->GetWindow()) continue;
        if (auto* PC=Cast<AExperimentPlayerController>(World->GetFirstPlayerController()))
        {
            if (bMap)
            {
                ADD_LATENT_AUTOMATION_COMMAND(FObserveMapAxis(Test,*PC,*View,bMove));
            }
            else
            {
                ADD_LATENT_AUTOMATION_COMMAND(FObserveFirstPersonAxis(Test,*PC,*View,bMove));
            }
            return true;
        }
    }
    Test.AddError(TEXT("Requires a windowed game viewport"));
    return false;
}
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
bool FTreePresentationCheck::RunTest(const FString&) { return QueueTreeProbe(*this); }
bool FRainPresentationCheck::RunTest(const FString&) { return QueueRainProbe(*this); }
bool FSavePresentationCheck::RunTest(const FString&) { return QueueSaveProbe(*this); }
bool FTurnPresentationCheck::RunTest(const FString&) { return QueueAxisProbe(*this,false); }
bool FMovePresentationCheck::RunTest(const FString&) { return QueueAxisProbe(*this,true); }
bool FZoomPresentationCheck::RunTest(const FString&) { return QueueAxisProbe(*this,false,true); }
bool FRotatePresentationCheck::RunTest(const FString&) { return QueueAxisProbe(*this,true,true); }
bool FSlashPresentationCheck::RunTest(const FString&) { return QueueCombatProbe(*this,ECombatSample::Slash); }
bool FAimPresentationCheck::RunTest(const FString&) { return QueueCombatProbe(*this,ECombatSample::Aim); }
bool FLaunchPresentationCheck::RunTest(const FString&) { return QueueCombatProbe(*this,ECombatSample::Launch); }
#endif
