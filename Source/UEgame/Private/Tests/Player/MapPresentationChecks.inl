// Included inside ViewPresentationChecks.cpp to share its native Present
// markers, single-window checks and pixel capture without a second observer.
class FObserveMapAxis final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakPtr<SWindow> Window;
    FViewport* const Surface;
    TWeakObjectPtr<USphericalMinimapComponent> Map;
    const bool bRotate;
    double InspectFrom{},Gain{1.};
    const double Deadline=FPlatformTime::Seconds()+45.;
    FViewPresentMarkers& Markers=FViewPresentMarkers::Instance();
    FViewPixelCapture Pixels;
    FPlayerAimFrame Baseline{};
    FIntRect Rect{};
    TWeakObjectPtr<const USphericalMinimapWidget> Image;
    TWeakObjectPtr<const UObject> Texture;
    experiment::diagnostics::InputKey Key{};
    uint64 Sent{},Expected{},Received{},Entered{},Applied{},Captured{},Drawn{};
    uint64 InputFrame{},EnteredFrame{},AppliedFrame{},CaptureFrame{},Frame{},NextFrame{};
    uint64 Serial{},Delta{},Revision{},LastInput{},LastControl{};
    FQuat Orientation=FQuat::Identity;
    float Distance{};
    int32 Count{},Notifications{};
    bool bRequested{},bHeld{},bActive{};
    const TCHAR* Failure=nullptr;

    float Amount() const { return (Count%2 ? -1.f : 1.f)*(bRotate ? 40.f : 1.f); }

    void Button(FKey Name,bool bDown)
    {
        auto* View=Viewport.Get();
        if (View && Surface && View->Viewport==Surface)
            View->InputKey(FInputKeyEventArgs::CreateSimulated(Name,bDown ? IE_Pressed : IE_Released,
                bDown ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,Surface));
    }

    void Observe(AExperimentPlayerController& PC,const FPlayerAxisTrace& Signal)
    {
        if (!Sent || Frame || Failure || Player.Get()!=&PC) return;
        using Point=FPlayerAxisTrace::EPoint;
        if (Signal.Point==Point::Raw)
        {
            const auto& Event=*Signal.Raw;
            if (Received || !Event.IsSimulatedInput() || Event.EventTimestamp!=Expected || Event.Viewport!=Surface ||
                Event.InputDevice!=FInputDeviceId::CreateFromInternalId(0) || Event.Event!=IE_Axis ||
                Event.Key!=(bRotate ? EKeys::MouseX : EKeys::MouseWheelAxis) || Event.AmountDepressed!=Amount())
            {
                Failure=TEXT("Unexpected device or mixed input during the map sample");
                return;
            }
            InputFrame=GFrameCounter;
            Received=Event.EventTimestamp;
            Key={Baseline.Binding.Run,Baseline.Binding.RecoveryGeneration,Signal.Epoch,Signal.Id};
            return;
        }
        if (!Received || Entered || Signal.Epoch!=Key.controlEpoch || !Signal.Value.Equals(FVector2D(Amount()*Gain,0.),1.e-5) ||
            Signal.Point!=(bRotate ? Point::MapRotate : Point::MapZoom))
        {
            Test.AddInfo(FString::Printf(TEXT("Map rejected point=%d frame=%llu inputFrame=%llu epoch=%llu expectedEpoch=%llu ")
                TEXT("value=(%.8f,%.8f) expectedX=%.8f entered=%llu"),int32(Signal.Point),GFrameCounter,
                InputFrame,Signal.Epoch,Key.controlEpoch,Signal.Value.X,Signal.Value.Y,Amount()*Gain,Entered));
            Failure=TEXT("Map axis was interrupted, repeated or mixed with other controls");
            return;
        }
        Entered=Signal.Entered;
        EnteredFrame=GFrameCounter;
    }

    void ObserveMap(const USphericalMinimapComponent& Source,const FMapPresentationTrace& Signal)
    {
        if (!Sent || Frame || Failure || Map.Get()!=&Source) return;
        using Point=FMapPresentationTrace::EPoint;
        if (Signal.Point==Point::Captured)
        {
            if (!Applied || Captured || !Signal.Orientation.Equals(Orientation) || Signal.Distance!=Distance ||
                Source.GetBindingGeneration()!=Revision || Source.GetDisplayedTarget()!=Texture.Get())
            {
                Failure=TEXT("An unexpected or unrelated map capture preceded the changed image");
                return;
            }
            Captured=FPlatformTime::Cycles64();
            CaptureFrame=GFrameCounter;
            ++Serial;
            return;
        }
        if (!Entered || Applied || GFrameCounter!=EnteredFrame ||
            Signal.Point!=(bRotate ? Point::Rotated : Point::Zoomed) ||
            !FMath::IsNearlyEqual(Signal.Delta,bRotate ? 20.*Gain : Amount()*8.,.0001))
        {
            Test.AddInfo(FString::Printf(TEXT("Map transform point=%d frame=%llu enteredFrame=%llu delta=%.8f"),
                int32(Signal.Point),GFrameCounter,EnteredFrame,Signal.Delta));
            Failure=TEXT("Wrong map transformation or ambiguous axis application");
            return;
        }
        Applied=FPlatformTime::Cycles64();
        AppliedFrame=GFrameCounter;
        Orientation=Signal.Orientation;
        Distance=Signal.Distance;
        Delta=FMath::RoundToInt64(FMath::Abs(Signal.Delta)*1000.);
        ++Notifications;
    }

    void Paint(const USphericalMinimapWidget& Widget,const UObject* Target,const SWindow* Actual,FIntRect Bounds)
    {
        auto* PC=Player.Get();
        auto* View=Viewport.Get();
        const auto* Component=Map.Get();
        if (!PC || !View || !Component || Failure || Widget.GetOwningPlayer()!=PC || !PC->IsMapInspecting()) return;
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        if (Actual!=Window.Pin().Get() || !Target || Target!=Component->GetDisplayedTarget() ||
            !Camera || !Camera->GetFinalAim() || !SingleView(*View,*PC,*Camera->GetFinalAim(),Window,Surface))
        {
            if (Sent || Pixels.WantsBaseline()) Failure=TEXT("Map image lost its binding or unique game window");
            return;
        }
        const auto& Aim=Camera->GetFinalAim().GetValue();
        if (!Sent)
        {
            Baseline=Aim;
            Image=&Widget;
            Texture=Target;
            Revision=Component->GetBindingGeneration();
            Rect=Bounds;
            if (Pixels.WantsBaseline()) Pixels.OnDrawn(*View,false,Failure,&Rect);
            return;
        }
        if (Frame && GFrameCounter!=Frame) return;
        if (Image.Get()!=&Widget || Texture.Get()!=Target || Rect!=Bounds || Component->GetBindingGeneration()!=Revision ||
            Baseline.Binding!=Aim.Binding || Baseline.ViewRevision!=Aim.ViewRevision ||
            !Aim.Direction.Equals(Baseline.Direction,1.e-6) || !Aim.Origin.Equals(Baseline.Origin,.01))
        {
            Failure=TEXT("Map owner, placement, resource or camera changed");
            return;
        }
        if (!Captured) return; // The 30 Hz map has not refreshed yet.
        if (Frame || GFrameCounter!=CaptureFrame)
        {
            Failure=TEXT("Missing or ambiguous first paint of the refreshed map");
            return;
        }
        Drawn=FPlatformTime::Cycles64();
        Frame=GFrameCounter;
        bActive=IsProbeWindowActive(Window);
        Markers.Watch(Frame);
        Pixels.OnDrawn(*View,true,Failure,&Rect);
    }

    void Record(const FPresentBracket& Pair)
    {
        Test.AddInfo(FString::Printf(TEXT("ViewProbe Sample=%d PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
            TEXT("Sent=%llu Received=%llu Entered=%llu Applied=%llu Revision=%llu Frame=%llu Drawn=%llu ")
            TEXT("BeginQpc=%llu EndQpc=%llu Starts=%d Ends=%d Notifications=%d ")
            TEXT("Kind=%d Views=%d Windows=%d InputFrame=%llu AppliedFrame=%llu Serial=%llu Delta=%llu ")
            TEXT("Expected=%llu EnteredFrame=%llu Active=%d Captured=%llu CaptureFrame=%llu ")
            TEXT("MapLeft=%d MapTop=%d MapRight=%d MapBottom=%d AxisPpm=%llu"),
            Count+1,FPlatformProcess::GetCurrentProcessId(),Key.run,Key.recoveryGeneration,Key.controlEpoch,Key.inputId,
            Sent,Received,Entered,Applied,Revision,Frame,Drawn,Pair.Begin,Pair.End,Pair.Starts,Pair.Ends,
            Notifications,bRotate ? 4 : 3,Frame ? 1 : 0,Frame ? 1 : 0,InputFrame,AppliedFrame,Serial,Delta,
            Expected,EnteredFrame,bActive ? 1 : 0,Captured,CaptureFrame,Rect.Min.X,Rect.Min.Y,Rect.Max.X,Rect.Max.Y,
            uint64(FMath::RoundToInt64(Gain*1.e6))));
    }

public:
    FObserveMapAxis(FAutomationTestBase& In,AExperimentPlayerController& PC,UGameViewportClient& View,bool bDrag)
        : Test(In),Player(&PC),Viewport(&View),Window(View.GetWindow()),Surface(View.Viewport),
          Map(PC.FindComponentByClass<USphericalMinimapComponent>()),bRotate(bDrag),NextFrame(GFrameCounter+12)
    {
        Markers.Watch(0);
        IModularFeatures::Get().RegisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
        FPlayerAxisTrace::Observed().AddRaw(this,&FObserveMapAxis::Observe);
        FMapPresentationTrace::Observed().AddRaw(this,&FObserveMapAxis::ObserveMap);
        FMapPresentationTrace::Painted().AddRaw(this,&FObserveMapAxis::Paint);
    }
    ~FObserveMapAxis()
    {
        FMapPresentationTrace::Painted().RemoveAll(this);
        FMapPresentationTrace::Observed().RemoveAll(this);
        FPlayerAxisTrace::Observed().RemoveAll(this);
        if (bHeld) Button(EKeys::LeftMouseButton,false);
        if (bRequested && Player.IsValid() && Player->IsMapInspecting())
        {
            Button(EKeys::M,true);
            Button(EKeys::M,false);
        }
        IModularFeatures::Get().UnregisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
    }

    bool Update() override
    {
        auto* PC=Player.Get();
        auto* View=Viewport.Get();
        if (Failure || !PC || !View || !Map.IsValid() || !Surface || View->Viewport!=Surface || !Window.IsValid() ||
            (Sent && !Frame && (!PC->IsMapInspecting() || !CanRenderWorld(*View) || Captured)) ||
            FPlatformTime::Seconds()>Deadline)
        {
            if (Sent) Record(Markers.Read());
            Test.AddError(Failure ? Failure : TEXT("Missing map binding, painted refresh or Present interval"));
            return true;
        }
        if (Sent)
        {
            if (!Frame || GFrameCounter<Frame+6) return false;
            const auto Pair=Markers.Read();
            if (!Pair.End || Pixels.Pending()) return false;
            Record(Pair);
            if (!Test.TestTrue(TEXT("One accepted map axis, actual transform, capture, image paint and Present interval"),
                Notifications==1 && Key.inputId>LastInput && Key.run && Key.controlEpoch && Revision &&
                (!Count || Key.controlEpoch==LastControl) && InputFrame && InputFrame==Baseline.GameFrame &&
                InputFrame+1==EnteredFrame && EnteredFrame==AppliedFrame && AppliedFrame==CaptureFrame &&
                Delta==uint64(FMath::RoundToInt64(bRotate ? 20000.*Gain : 8000.)) &&
                CaptureFrame==Frame && Received==Expected && Received>=Sent && Entered>=Received && Applied>=Entered &&
                Captured>=Applied && Drawn>=Captured && Pair.Starts==1 && Pair.Ends==1 &&
                Pair.Begin>=Drawn && Pair.End>=Pair.Begin)) return true;
            if (!Pixels.Record(Test,Count+1,Key.inputId,Frame)) return true;
            LastInput=Key.inputId;
            LastControl=Key.controlEpoch;
            Sent=Frame=0;
            NextFrame=GFrameCounter+6;
            if (++Count==6) return true;
        }
        auto* Hero=Cast<AExperimentCharacter>(PC->GetPawn());
        if (GFrameCounter<NextFrame || !CanRenderWorld(*View) || !PC->IsPlayerControlReady() ||
            !Hero || !Hero->CanPlay() || !Hero->PlayerMovement()->IsMotionGrounded()) return false;
        if (!bRequested)
        {
            if (!PC->HasGameplayControl()) return false;
            bRequested=true;
            Button(EKeys::M,true);
            Button(EKeys::M,false);
            NextFrame=GFrameCounter+12;
            return false;
        }
        if (!PC->IsMapInspecting()) return false;
        // Allow the inspection image to settle before taking the first baseline.
        // Never delay a response once its raw event has been sent.
        if (!InspectFrom) InspectFrom=FPlatformTime::Seconds();
        if (FPlatformTime::Seconds()-InspectFrom<.5) return false;
        if (bRotate && !bHeld)
        {
            FInputAxisProperties Axis;
            if (!PC->PlayerInput || !PC->PlayerInput->GetAxisProperties(EKeys::Mouse2D,Axis) ||
                !FMath::IsFinite(Axis.Sensitivity) || Axis.Sensitivity<=0.f || Axis.Sensitivity>9.f)
            {
                Failure=TEXT("Expected a measurable Mouse2D sensitivity for one map rotation");
                return false;
            }
            Gain=Axis.Sensitivity;
            bHeld=true;
            Button(EKeys::LeftMouseButton,true);
            NextFrame=GFrameCounter+6;
            return false;
        }
        if (Baseline.GameFrame!=GFrameCounter || !Revision || Baseline.Binding!=Hero->PlayerMovement()->GetMotionKey() ||
            !Hero->GetVelocity().IsNearlyZero(.01) || !Pixels.BeforeInput(Baseline.GameFrame,Failure)) return false;
        Key={};
        Received=Entered=Applied=Captured=Drawn=InputFrame=EnteredFrame=AppliedFrame=CaptureFrame=Delta=0;
        Notifications=0;
        bActive=false;
        Markers.Watch(0);
        Sent=FPlatformTime::Cycles64();
        auto Event=FInputKeyEventArgs::CreateSimulated(bRotate ? EKeys::MouseX : EKeys::MouseWheelAxis,IE_Axis,
            Amount(),1,FInputDeviceId::CreateFromInternalId(0),false,Surface);
        Expected=Event.EventTimestamp;
        Event.DeltaTime=Hero->GetWorld()->GetDeltaSeconds();
        View->InputAxis(Event);
        if (!Received && !Failure) Failure=TEXT("Map input did not reach its controller");
        return false;
    }
};
