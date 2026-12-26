// Shares the one-window, Render/RHI and pixel checks in ViewPresentationChecks.cpp.
enum class ECombatSample : uint8 { Slash=5, Aim, Launch };

class FObserveCombatFeedback final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakPtr<SWindow> Window;
    FViewport* const Surface;
    const ECombatSample Kind;
    const EPlayerAttack Attack;
    const bool bAim,bPress,bFirstPerson;
    const double Deadline=FPlatformTime::Seconds()+45.;
    FViewPresentMarkers& Markers=FViewPresentMarkers::Instance();
    FViewPixelCapture Pixels;
    TUniquePtr<FCombatPresentationProbe> Probe;
    FPlayerAimFrame Before{};
    FIntRect Region{};
    FCombatInputTrace Edge{};
    FKey Button;
    uint64 NextFrame{},Sent{},Expected{},Raw{},RawControl{},InputFrame{},AppliedFrame{},Frame{},Drawn{},Serial{};
    uint64 LastInput{},LastControl{};
    int32 Count{},Stable{},Notifications{};
    bool bHeld{},bSwitched{},bActive{};
    const TCHAR* Failure=nullptr;

    void SendButton(FKey Name,bool bDown)
    {
        auto* View=Viewport.Get();
        if (View && Surface && View->Viewport==Surface)
            View->InputKey(FInputKeyEventArgs::CreateSimulated(Name,bDown ? IE_Pressed : IE_Released,
                bDown ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,Surface));
    }

    void RetireGesture(bool bAbort)
    {
        Probe.Reset();
        // Rock release normally fires. Invalidate the held gesture first, also
        // when a sample fails between a release and the next input batch.
        if (Player.IsValid() && ((bAbort && (Sent || bHeld)) || (bHeld && bAim)))
            Player->InterruptPlayerInput(EPlayerInterruption::Focus);
        if (bHeld) SendButton(Button,false);
        bHeld=false;
    }

    void ObserveRaw(AExperimentPlayerController& PC,const FPlayerAxisTrace& Value)
    {
        if (!Sent || Frame || Failure || Player.Get()!=&PC) return;
        using Point=FPlayerAxisTrace::EPoint;
        if (Value.Point==Point::MoveAxis && Value.Value.IsZero()) return;
        if (Value.Point!=Point::Raw || Raw || !Value.Raw || !Value.Raw->IsSimulatedInput() ||
            Value.Raw->Viewport!=Surface || Value.Raw->InputDevice!=FInputDeviceId::CreateFromInternalId(0) ||
            Value.Raw->EventTimestamp!=Expected || Value.Raw->Key!=Button ||
            Value.Raw->Event!=(bPress ? IE_Pressed : IE_Released) ||
            Value.Raw->AmountDepressed!=(bPress ? 1.f : 0.f))
        {
            Failure=TEXT("Interrupted, foreign or mixed input before combat draw");
            return;
        }
        Raw=Value.Raw->EventTimestamp;
        RawControl=Value.Epoch;
        InputFrame=GFrameCounter;
    }

    void ObserveEdge(AExperimentPlayerController& PC,const FCombatInputTrace& Value)
    {
        if (!Sent || Frame || Failure || Player.Get()!=&PC) return;
        Edge=Value;
        AppliedFrame=GFrameCounter;
        const auto& Key=Value.Input;
        if (++Notifications!=1 || !Raw || Value.Received!=Raw || Key.controlEpoch!=RawControl ||
            Key.run!=Before.Binding.Run || Key.recoveryGeneration!=Before.Binding.RecoveryGeneration ||
            Value.Button!=Button || Value.Attack!=Attack || Value.bPressed!=bPress ||
            Value.ViewRevision!=Before.ViewRevision || InputFrame+1!=AppliedFrame)
            Failure=TEXT("Accepted combat edge does not match the simulated event and camera");
    }

    void OnDrawn()
    {
        if (Frame || Failure) return;
        auto* PC=Player.Get();
        auto* View=Viewport.Get();
        const auto* Camera=PC ? Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager) : nullptr;
        if (!View || !Camera || !Camera->GetFinalAim() || Camera->GetFinalAim()->bFirstPerson!=bFirstPerson ||
            !SingleView(*View,*PC,*Camera->GetFinalAim(),Window,Surface))
        {
            Stable=0;
            if (Sent || Pixels.WantsBaseline()) Failure=TEXT("Ambiguous combat draw, camera or game window");
            return;
        }
        const auto& Aim=*Camera->GetFinalAim();
        const auto Area=FCombatPresentationProbe::Region(Attack,bAim,Surface->GetSizeXY());
        const bool bStill=Aim.Binding==Before.Binding && Aim.ViewRevision==Before.ViewRevision &&
            Aim.GameFrame==Before.GameFrame+1 && Aim.ViewSerial>Before.ViewSerial && Region==Area &&
            Aim.Origin.Equals(Before.Origin,.01) && Aim.Direction.Equals(Before.Direction,1.e-6);
        if (!Sent)
        {
            Stable=bStill ? Stable+1 : 0;
            Before=Aim;
            Region=Area;
            if (Pixels.WantsBaseline()) Pixels.OnDrawn(*View,false,Failure,&Region);
            return;
        }
        if (!bStill || Notifications!=1 || !Probe || GFrameCounter!=AppliedFrame)
        {
            Failure=TEXT("Combat request rejected, late or missing on the first draw");
            return;
        }
        Probe->OnDrawn(Edge.Input,Aim,Failure);
        if (Failure) return;
        Frame=GFrameCounter;
        Serial=Aim.ViewSerial;
        Drawn=FPlatformTime::Cycles64();
        bActive=IsProbeWindowActive(Window);
        Markers.Watch(Frame);
        Pixels.OnDrawn(*View,true,Failure,&Region);
    }

    void Record(const FPresentBracket& Pair)
    {
        const auto& Key=Edge.Input;
        Test.AddInfo(FString::Printf(TEXT("ViewProbe Sample=%d PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
            TEXT("Sent=%llu Received=%llu Entered=%llu Applied=%llu Revision=%llu Frame=%llu Drawn=%llu ")
            TEXT("BeginQpc=%llu EndQpc=%llu Starts=%d Ends=%d Notifications=%d Expected=%llu Active=%d ")
            TEXT("Kind=%d FirstPerson=%d Views=%d Windows=%d InputFrame=%llu EnteredFrame=%llu AppliedFrame=%llu ")
            TEXT("Serial=%llu RegionLeft=%d RegionTop=%d RegionRight=%d RegionBottom=%d"),
            Count+1,FPlatformProcess::GetCurrentProcessId(),Key.run,Key.recoveryGeneration,Key.controlEpoch,Key.inputId,
            Sent,Edge.Received,Edge.Entered,Edge.Applied,Edge.ViewRevision,Frame,Drawn,Pair.Begin,Pair.End,
            Pair.Starts,Pair.Ends,Notifications,Expected,int32(bActive),int32(Kind),int32(bFirstPerson),
            Frame ? 1 : 0,Frame ? 1 : 0,InputFrame,AppliedFrame,AppliedFrame,Serial,
            Region.Min.X,Region.Min.Y,Region.Max.X,Region.Max.Y));
    }

    void Sample(AExperimentPlayerController& PC,UGameViewportClient& View)
    {
        Edge={};
        Notifications=0;
        bActive=false;
        Raw=RawControl=InputFrame=AppliedFrame=Frame=Drawn=Serial=0;
        Markers.Watch(0);
        Sent=FPlatformTime::Cycles64();
        const auto Event=FInputKeyEventArgs::CreateSimulated(Button,bPress ? IE_Pressed : IE_Released,
            bPress ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,Surface);
        Expected=Event.EventTimestamp;
        Probe=MakeUnique<FCombatPresentationProbe>(PC,Attack,bAim,Expected);
        bHeld=bPress;
        View.InputKey(Event);
        if (!Failure && !Raw) Failure=TEXT("Combat input did not reach the player controller");
    }

public:
    FObserveCombatFeedback(FAutomationTestBase& In,AExperimentPlayerController& PC,UGameViewportClient& View,ECombatSample InKind)
        :Test(In),Player(&PC),Viewport(&View),Window(View.GetWindow()),Surface(View.Viewport),Kind(InKind),
         Attack(Kind==ECombatSample::Slash ? EPlayerAttack::Horizontal : EPlayerAttack::Rock),
         bAim(Kind==ECombatSample::Aim),bPress(Kind!=ECombatSample::Launch),bFirstPerson(Kind!=ECombatSample::Slash),
         NextFrame(GFrameCounter+12)
    {
        Markers.Watch(0);
        IModularFeatures::Get().RegisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
        FPlayerAxisTrace::Observed().AddRaw(this,&FObserveCombatFeedback::ObserveRaw);
        FCombatInputTrace::Observed().AddRaw(this,&FObserveCombatFeedback::ObserveEdge);
        View.OnDrawn().AddRaw(this,&FObserveCombatFeedback::OnDrawn);
    }

    ~FObserveCombatFeedback()
    {
        if (Viewport.IsValid()) Viewport->OnDrawn().RemoveAll(this);
        FCombatInputTrace::Observed().RemoveAll(this);
        FPlayerAxisTrace::Observed().RemoveAll(this);
        RetireGesture(true);
        IModularFeatures::Get().UnregisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
    }

    bool Update() override
    {
        auto* PC=Player.Get();
        auto* View=Viewport.Get();
        if (Failure || !PC || !View || !Surface || View->Viewport!=Surface || !Window.IsValid() ||
            (Sent && !Frame && GFrameCounter>InputFrame) || FPlatformTime::Seconds()>Deadline)
        {
            if (Sent) Record(Markers.Read());
            Test.AddError(FString::Printf(TEXT("Combat sample %d Kind=%d Input=%llu Raw=%llu: %s"),
                Count+1,int32(Kind),Edge.Input.inputId,Raw,Failure ? Failure :
                TEXT("Missing combat readiness, matched draw or RHI Present bracket")));
            return true;
        }
        if (Sent)
        {
            if (!Frame || GFrameCounter<Frame+6) return false;
            const auto Pair=Markers.Read();
            if (!Pair.End || Pixels.Pending()) return false;
            Record(Pair);
            const auto& Key=Edge.Input;
            if (!Test.TestTrue(TEXT("Single accepted combat edge, first game draw and Present bracket"),
                Notifications==1 && Key.inputId>LastInput && Key.run && Key.controlEpoch &&
                (!Count || Key.controlEpoch==LastControl+uint64(bAim)) &&
                InputFrame==Before.GameFrame && InputFrame+1==AppliedFrame && AppliedFrame==Frame &&
                Raw==Expected && Edge.Received==Raw && Raw>=Sent && Edge.Entered>=Raw &&
                Edge.Applied>=Edge.Entered && Drawn>=Edge.Applied && Pair.Starts==1 && Pair.Ends==1 &&
                Pair.Begin>=Drawn && Pair.End>=Pair.Begin)) return true;
            if (!Probe->Record(Test,Count+1) || !Pixels.Record(Test,Count+1,Key.inputId,Frame)) return true;
            LastInput=Key.inputId;
            LastControl=Key.controlEpoch;
            RetireGesture(false);
            Sent=Frame=0;
            Stable=0;
            NextFrame=GFrameCounter+8;
            if (++Count==6) return true;
        }
        auto* Hero=Cast<AExperimentCharacter>(PC->GetPawn());
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        if (GFrameCounter<NextFrame || !CanRenderWorld(*View) || !PC->HasGameplayControl() ||
            !Hero || !Hero->CanPlay() || !Hero->PlayerMovement()->IsMotionGrounded() ||
            !Camera || !Camera->GetFinalAim()) return false;
        if (Camera->GetFinalAim()->bFirstPerson!=bFirstPerson)
        {
            if (!Count && !bSwitched)
            {
                bSwitched=true;
                SendButton(EKeys::V,true);
                SendButton(EKeys::V,false);
                NextFrame=GFrameCounter+8;
            }
            return false;
        }
        if (Stable<3 || Before.GameFrame!=GFrameCounter || Before.Binding!=Hero->PlayerMovement()->GetMotionKey() ||
            Before.ViewRevision!=Camera->GetViewRevision() || !Hero->GetVelocity().IsNearlyZero(.01) ||
            !Hero->GetPendingMovementInputVector().IsNearlyZero()) return false;
        auto* Combat=Cast<UExperimentCombatWorldComponent>(Hero->ConsumeAttack.GetUObject());
        if (!Combat || !Combat->IsCombatReady()) return false;
        const auto* Weapon=Combat->FindWeapon(Before.Binding);
        if (!IsValid(Weapon) || Weapon->ReadWeapon().Swing) return false;
        if (!Button.IsValid())
        {
            const auto* Config=Hero->GetPlayerConfig();
            const auto* Action=Config->Action(bFirstPerson ? TEXT("Rock") : TEXT("Horizontal"));
            for (const auto& Map:Config->Gameplay->GetMappings())
                if (Map.Action==Action && !Map.Key.IsGamepadKey()) { Button=Map.Key; break; }
            if (!Button.IsValid())
            {
                Test.AddError(TEXT("Missing mapped keyboard or mouse combat input"));
                return true;
            }
        }
        if (PC->IsAiming(EPlayerAttack::Fireball) || PC->IsAiming(EPlayerAttack::Rock)!=bHeld)
        {
            Test.AddError(TEXT("Unexpected aim state before the simulated combat event"));
            return true;
        }
        if (!bPress && !bHeld)
        {
            // Establish the real hold before timing the release.
            bHeld=true;
            SendButton(Button,true);
            NextFrame=GFrameCounter+6;
            return false;
        }
        if (!Pixels.BeforeInput(Before.GameFrame,Failure)) return false;
        Sample(*PC,*View);
        return false;
    }
};

bool QueueCombatProbe(FAutomationTestBase& Test,ECombatSample Kind)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        auto* View=World ? World->GetGameViewport() : nullptr;
        if (!View || World->WorldType!=EWorldType::Game || !View->Viewport || !View->GetWindow()) continue;
        if (auto* PC=Cast<AExperimentPlayerController>(World->GetFirstPlayerController()))
        {
            ADD_LATENT_AUTOMATION_COMMAND(FObserveCombatFeedback(Test,*PC,*View,Kind));
            return true;
        }
    }
    Test.AddError(TEXT("Requires a windowed game viewport"));
    return false;
}
