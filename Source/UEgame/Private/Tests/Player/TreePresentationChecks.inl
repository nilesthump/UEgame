// The first accepted swing and the switch during flight are distinct input
// intervals. Material changes happen on later positive-duration combat steps.
class FObserveTreePresentation final : public IAutomationLatentCommand
{
    using FKeyState=experiment::material::GeometryKey;
    using ETimber=experiment::TimberKind;
    enum class EShot { First, Repeat, Switch };
    struct FAttempt
    {
        EShot Kind{};
        FViewSwitchTrace Edge{};
        uint64 Sent{},Expected{},Control{},AppliedFrame{},Frame{},Drawn{},Serial{};
        int32 Notifications{};
        bool bActive{},bRecorded{};
    } A;
    struct FStrike
    {
        uint64 Input{},Frame{},Action{},Before{},After{};
    };
    TArray<FStrike,TInlineAllocator<8>> Strikes;
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<ATreeMaterialActor> Log;
    TWeakPtr<SWindow> Window;
    FViewport* Surface{};
    FViewPresentMarkers& Markers=FViewPresentMarkers::Instance();
    FViewPixelCapture Pixels;
    TUniquePtr<FCombatPresentationProbe> Probe;
    FPlayerAimFrame Before{};
    FIntRect Region{};
    FSphericalMotionKey Binding{};
    FSphericalNavBinding Chart{};
    FKeyState Initial{},SplitLog{};
    FTransform PriorPose{};
    FKey Swing,Held;
    uint64 Lineage{},InitialNav{},CutFrame{},CutAt{},CutGeometry{},CutId{},CutNav{};
    uint64 SplitFrame{},SplitAt{},StumpGeometry{},PrePose{},Pose{};
    double Deadline{},NextAttack{};
    int32 Stable{};
    bool bWalking{},bPrePending{},bPending{},bStepping{},bStepped{};
    FVector SidestepStart{};
    const TCHAR* Failure=nullptr;

    void SetDown(FKey Key,bool bDown)
    {
        auto* View=Viewport.Get();
        if (View && Surface && View->Viewport==Surface)
            View->InputKey(FInputKeyEventArgs::CreateSimulated(Key,bDown ? IE_Pressed : IE_Released,
                bDown ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,Surface));
    }
    void Release()
    {
        if (bWalking) SetDown(EKeys::W,false);
        bWalking=false;
        if (bStepping) SetDown(EKeys::D,false);
        bStepping=false;
        if (Held.IsValid()) SetDown(Held,false);
        Held=FKey();
    }
    void Raw(AExperimentPlayerController& PC,const FPlayerAxisTrace& Event)
    {
        if (!A.Sent || A.Frame || Failure || Player.Get()!=&PC) return;
        const auto* E=Event.Raw;
        if (A.Control || Event.Point!=FPlayerAxisTrace::EPoint::Raw || !E || !E->IsSimulatedInput() ||
            E->InputDevice!=FInputDeviceId::CreateFromInternalId(0) || E->Viewport!=Surface ||
            E->Event!=IE_Pressed || E->Key!=Held || E->EventTimestamp!=A.Expected ||
            E->AmountDepressed!=1.f || GFrameCounter!=Before.GameFrame)
            Failure=TEXT("Interrupted or mixed tree input");
        A.Control=Event.Epoch;
    }
    void Edge(AExperimentPlayerController& PC,const FViewSwitchTrace& Value,bool bSwitch)
    {
        if (Failure || Player.Get()!=&PC) return;
        if (!A.Sent || A.Frame)
        {
            Failure=TEXT("Unexpected extra attack or switch during the tree observation");
            return;
        }
        A.Edge=Value;
        A.AppliedFrame=GFrameCounter;
        const auto& K=Value.Input;
        if (++A.Notifications!=1 || bSwitch!=(A.Kind==EShot::Switch) || !A.Control ||
            A.Control!=K.controlEpoch || K.run!=Binding.Run || K.recoveryGeneration!=Binding.RecoveryGeneration ||
            !K.inputId || (!Strikes.IsEmpty() && K.inputId<=Strikes.Last().Input) ||
            Value.Received!=A.Expected || A.Expected<A.Sent || Value.Entered<Value.Received ||
            Value.Applied<Value.Entered || Value.ViewRevision!=Before.ViewRevision+uint64(bSwitch) ||
            A.AppliedFrame!=Before.GameFrame+1)
            Failure=TEXT("Unexpected tree input identity, revision or first response frame");
    }
    void Switch(AExperimentPlayerController& PC,const FViewSwitchTrace& Value) { Edge(PC,Value,true); }
    void Slash(AExperimentPlayerController& PC,const FCombatInputTrace& Value)
    {
        if (Failure || Player.Get()!=&PC) return;
        if (Value.Button!=Swing || Value.Attack!=EPlayerAttack::Horizontal || !Value.bPressed)
            Failure=TEXT("Expected the mapped horizontal press");
        Edge(PC,{Value.Input,Value.Received,Value.Entered,Value.Applied,Value.ViewRevision},false);
    }

    bool Mapped(const ATreeMaterialActor& Tree) const
    {
        const auto& K=Tree.CaptureMaterial().Key;
        auto* Body=Tree.Geometry();
        auto* Nav=Director->GetWorldNavigation();
        return IsValid(Nav) && IsValid(Body) && Body->CollisionSnapshot().Revision==K.geometryRevision &&
            Body->IsQueryCollisionEnabled() && Body->GetComponentTransform().Equals(Tree.GetActorTransform()) &&
            Nav->MatchesObstacle(K.entity,K.generation,K.geometryRevision,K.poseRevision);
    }
    bool Moving(bool bResponse,bool bCheckOnly=false)
    {
        const auto* Tree=Log.Get();
        if (!Tree || !Tree->Motion() || !Mapped(*Tree)) return false;
        const auto& K=Tree->CaptureMaterial().Key;
        const auto& State=Tree->Motion()->CaptureMotion();
        const auto* Nav=Director->GetWorldNavigation();
        // PendingBuild withdraws the published revision. It does not prove a worker is busy.
        const bool bDirty=Nav->GetBuildStatus()==ESphericalNavResult::PendingBuild;
        if (!bDirty || K.entity!=SplitLog.entity || K.generation!=SplitLog.generation ||
            K.geometryRevision!=SplitLog.geometryRevision || State.Mode!=ETreeMotion::Fall ||
            State.Block!=ETreeBlock::None || K.poseRevision<=(bResponse ? PrePose : SplitLog.poseRevision) ||
            Tree->GetActorTransform().Equals(PriorPose,1.e-6)) return false;
        if (bCheckOnly) return true;
        (bResponse ? Pose : PrePose)=K.poseRevision;
        (bResponse ? bPending : bPrePending)=bDirty;
        PriorPose=Tree->GetActorTransform();
        return true;
    }

    void OnDrawn()
    {
        if (Failure || A.Frame || (!A.Sent && !Pixels.WantsBaseline())) return;
        const bool bSwitch=A.Kind==EShot::Switch;
        auto* PC=Player.Get();
        auto* View=Viewport.Get();
        const auto* Camera=PC ? Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager) : nullptr;
        if (!Director.IsValid() || !View || !Camera || !Camera->GetFinalAim() || !PC->HasGameplayControl() ||
            !SingleView(*View,*PC,*Camera->GetFinalAim(),Window,Surface))
        {
            Failure=TEXT("Missing sole game window or tree camera");
            return;
        }
        const auto& Aim=*Camera->GetFinalAim();
        if (!A.Sent)
        {
            Pixels.OnDrawn(*View,false,Failure,bSwitch ? nullptr : &Region);
            return;
        }
        if (A.Notifications!=1 || GFrameCounter!=A.AppliedFrame || Aim.Binding!=Binding ||
            Aim.ViewRevision!=A.Edge.ViewRevision || Aim.ViewSerial<=Before.ViewSerial ||
            Aim.bFirstPerson!=bSwitch || (bSwitch && (Aim.Origin.Equals(Before.Origin,1.) || !Moving(true))))
        {
            Failure=TEXT("Missing first action draw or moving log with pending navigation");
            return;
        }
        if (!bSwitch)
        {
            const auto* Combat=Director->GetCombatWorld();
            const auto* Weapon=Combat ? Combat->FindWeapon(Binding) : nullptr;
            const auto* Blade=IsValid(Weapon) ? &Weapon->ReadWeapon() : nullptr;
            if (!Blade || !Blade->Swing || Blade->Swing->Elapsed!=0. || Blade->Swing->bVertical ||
                Blade->Swing->Action.source!=FCombatDataMapper::ToCore(Binding) || !Blade->Swing->Action.serial ||
                (!Strikes.IsEmpty() && Blade->Swing->Action.serial<=Strikes.Last().Action))
            {
                Failure=TEXT("No fresh horizontal swing");
                return;
            }
            if (Probe) Probe->OnDrawn(A.Edge.Input,Aim,Failure);
            if (Failure) return;
            const uint64 Geometry=Strikes.IsEmpty() ? Initial.geometryRevision : Strikes.Last().After;
            Strikes.Add(FStrike{A.Edge.Input.inputId,GFrameCounter,Blade->Swing->Action.serial,Geometry,Geometry});
        }
        A.Frame=GFrameCounter;
        A.Serial=Aim.ViewSerial;
        A.Drawn=FPlatformTime::Cycles64();
        A.bActive=IsProbeWindowActive(Window);
        if (A.Kind==EShot::Repeat) return;
        Markers.Watch(A.Frame);
        Pixels.OnDrawn(*View,true,Failure,bSwitch ? nullptr : &Region);
    }

    void Press(EShot Kind,const FPlayerAimFrame& Aim)
    {
        A={};
        A.Kind=Kind;
        Before=Aim;
        if (Kind!=EShot::Repeat)
        {
            if (!SingleView(*Viewport.Get(),*Player.Get(),Aim,Window,Surface))
            {
                Failure=TEXT("Missing unique pre-input tree view");
                return;
            }
            Region=FCombatPresentationProbe::Region(EPlayerAttack::Horizontal,false,Surface->GetSizeXY());
            if (!Pixels.BeforeInput(Aim.GameFrame,Failure)) return;
            if (Kind==EShot::Switch && !Moving(false))
            {
                Failure=TEXT("No moving log and pending navigation at the switch baseline");
                return;
            }
            Markers.Watch(0);
        }
        Held=Kind==EShot::Switch ? EKeys::V : Swing;
        A.Sent=FPlatformTime::Cycles64();
        const auto Event=FInputKeyEventArgs::CreateSimulated(Held,IE_Pressed,1.f,0,
            FInputDeviceId::CreateFromInternalId(0),false,Surface);
        A.Expected=Event.EventTimestamp;
        if (Kind==EShot::First)
            Probe=MakeUnique<FCombatPresentationProbe>(*Player.Get(),EPlayerAttack::Horizontal,false,A.Expected);
        Viewport->InputKey(Event);
        if (!A.Control && !Failure) Failure=TEXT("Missing raw tree input");
    }

    void Record(const FPresentBracket& Pair)
    {
        A.bRecorded=true;
        const auto& E=A.Edge;
        const bool bSwitch=A.Kind==EShot::Switch;
        FString Line=FString::Printf(TEXT("ViewProbe Sample=%d PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
            TEXT("Sent=%llu Received=%llu Entered=%llu Applied=%llu Revision=%llu Frame=%llu Drawn=%llu ")
            TEXT("BeginQpc=%llu EndQpc=%llu Starts=%d Ends=%d Notifications=%d Expected=%llu Active=%d ")
            TEXT("Kind=%d Views=1 Windows=1 InputFrame=%llu EnteredFrame=%llu AppliedFrame=%llu Serial=%llu"),
            bSwitch ? 2 : 1,FPlatformProcess::GetCurrentProcessId(),E.Input.run,E.Input.recoveryGeneration,
            E.Input.controlEpoch,E.Input.inputId,A.Sent,E.Received,E.Entered,E.Applied,E.ViewRevision,A.Frame,A.Drawn,
            Pair.Begin,Pair.End,Pair.Starts,Pair.Ends,A.Notifications,A.Expected,int32(A.bActive),bSwitch ? 10 : 9,
            Before.GameFrame,A.AppliedFrame,A.AppliedFrame,A.Serial);
        if (!bSwitch) Line+=FString::Printf(
            TEXT(" FirstPerson=0 RegionLeft=%d RegionTop=%d RegionRight=%d RegionBottom=%d"),
            Region.Min.X,Region.Min.Y,Region.Max.X,Region.Max.Y);
        Test.AddInfo(Line);
    }

    bool Track(ATreeMaterialActor& Tree,USphericalNavigationComponent& Nav)
    {
        const auto& M=Tree.CaptureMaterial();
        const auto& K=M.Key;
        if (K.generation!=Initial.generation || M.Wood.lineage!=Lineage ||
            K.geometryRevision<Strikes.Last().After || !Mapped(Tree)) return false;
        Strikes.Last().After=K.geometryRevision;
        if (!CutFrame && K.geometryRevision>Initial.geometryRevision)
        {
            if (Strikes.Num()!=1 || GFrameCounter<=Strikes[0].Frame || M.Wood.kind!=ETimber::Standing ||
                M.Wood.cuts.empty() || !M.Wood.cuts.front().id || Nav.GetBuildStatus()!=ESphericalNavResult::PendingBuild)
                return false;
            CutFrame=GFrameCounter;
            CutAt=FPlatformTime::Cycles64();
            CutGeometry=K.geometryRevision;
            CutId=M.Wood.cuts.front().id;
        }
        if (SplitFrame) return Log.IsValid() && M.Wood.kind==ETimber::Stump && K.geometryRevision==StumpGeometry;
        if (M.Wood.kind==ETimber::Standing)
            return !CutId || (!M.Wood.cuts.empty() && M.Wood.cuts.front().id==CutId);
        if (M.Wood.kind!=ETimber::Stump || K.geometryRevision<=CutGeometry || !CutNav ||
            GFrameCounter<=Strikes.Last().Frame) return false;
        // Discover the child by actual lineage once, outside either measured
        // input. A tree entity reservation can leave gaps or skip retired IDs.
        auto* Forest=Director->GetForest();
        for (TObjectIterator<ATreeMaterialActor> It;It;++It)
        {
            if (!IsValid(*It) || It->GetWorld()!=Tree.GetWorld() || It->IsActorBeingDestroyed()) continue;
            const auto& Child=It->CaptureMaterial();
            if (Child.Wood.kind!=ETimber::Log || Child.Wood.lineage!=Lineage ||
                Forest->FindMaterialActor(Child.Key.entity)!=*It) continue;
            if (Log.IsValid() || !Mapped(**It)) return false;
            Log=*It;
            SplitLog=Child.Key;
            PriorPose=It->GetActorTransform();
        }
        if (!Log.IsValid() || SplitLog.entity<=Initial.entity || SplitLog.entity>=100000 || !Log->Motion() ||
            Log->Motion()->CaptureMotion().Mode!=ETreeMotion::Fall) return false;
        SplitFrame=GFrameCounter;
        SplitAt=FPlatformTime::Cycles64();
        StumpGeometry=K.geometryRevision;
        return true;
    }

    void ReportStrikes()
    {
        for (const auto& Hit:Strikes)
            Test.AddInfo(FString::Printf(TEXT("Tree swing input=%llu frame=%llu action=%llu geometry=%llu->%llu"),
                Hit.Input,Hit.Frame,Hit.Action,Hit.Before,Hit.After));
    }
    bool Fail(const TCHAR* Why)
    {
        if (A.Sent && A.Kind!=EShot::Repeat && !A.bRecorded) Record(Markers.Read());
        ReportStrikes();
        const auto* Nav=Director.IsValid() ? Director->GetWorldNavigation() : nullptr;
        if (Log.IsValid() && Log->Motion() && IsValid(Nav))
        {
            const auto& K=Log->CaptureMaterial().Key;
            const auto& Motion=Log->Motion()->CaptureMotion();
            Test.AddInfo(FString::Printf(TEXT("Tree motion frame=%llu entity=%llu geometry=%llu splitPose=%llu livePose=%llu ")
                TEXT("changed=%d mode=%d block=%d remaining=%.5f retry=%.5f mapped=%d nav=%d"),
                uint64(GFrameCounter),K.entity,K.geometryRevision,SplitLog.poseRevision,K.poseRevision,
                int32(!Log->GetActorTransform().Equals(PriorPose,1.e-6)),int32(Motion.Mode),int32(Motion.Block),
                Motion.Remaining,Motion.RetrySeconds,int32(Mapped(*Log.Get())),int32(Nav->GetBuildStatus())));
        }
        Test.AddError(FString::Printf(TEXT("Tree probe swings=%d cut=%llu split=%llu pose=%llu->%llu: %s"),
            Strikes.Num(),CutFrame,SplitFrame,PrePose,Pose,Why));
        return true;
    }
    bool Finish(USphericalNavigationComponent& Nav,ATreeMaterialActor& Tree)
    {
        const auto Published=Nav.GetPublishedRevision();
        if (!Published) return false;
        const auto& K=Log->CaptureMaterial().Key;
        if (Published<=CutNav || K.entity!=SplitLog.entity || K.generation!=SplitLog.generation ||
            K.geometryRevision!=SplitLog.geometryRevision || K.poseRevision<Pose || !Mapped(*Log.Get()) ||
            !Log->Geometry()->ValidateStagedBody(true) || !Tree.Geometry()->ValidateStagedBody(true))
            return Fail(TEXT("Navigation did not publish the observed trunk and log"));
        ReportStrikes();
        Test.AddInfo(FString::Printf(TEXT("TreeProbe PID=%u Run=%llu Generation=%llu Binding=%llu Spatial=%llu Epoch=%llu ")
            TEXT("Entity=%llu EntityGeneration=%llu Lineage=%llu Swings=%d SlashInput=%llu SlashFrame=%llu SlashAction=%llu ")
            TEXT("InitialGeometry=%llu InitialNav=%llu CutFrame=%llu CutAt=%llu CutGeometry=%llu CutId=%llu CutNav=%llu ")
            TEXT("SplitFrame=%llu SplitAt=%llu StumpGeometry=%llu Log=%llu LogGeneration=%llu LogGeometry=%llu ")
            TEXT("SplitPose=%llu FallInput=%llu FallFrame=%llu PrePose=%llu Pose=%llu PrePending=%d Pending=%d ")
            TEXT("FinalFrame=%llu FinalPose=%llu FinalNav=%llu"),
            FPlatformProcess::GetCurrentProcessId(),Binding.Run,Binding.RecoveryGeneration,Binding.BindingRevision,
            Binding.SpatialRevision,Chart.Epoch,Initial.entity,Initial.generation,Lineage,Strikes.Num(),
            Strikes[0].Input,Strikes[0].Frame,Strikes[0].Action,Initial.geometryRevision,InitialNav,
            CutFrame,CutAt,CutGeometry,CutId,CutNav,SplitFrame,SplitAt,StumpGeometry,
            SplitLog.entity,SplitLog.generation,SplitLog.geometryRevision,SplitLog.poseRevision,
            A.Edge.Input.inputId,A.Frame,PrePose,Pose,int32(bPrePending),int32(bPending),
            uint64(GFrameCounter),K.poseRevision,Published));
        return true;
    }

    void Attach(AExperimentPlayerController& PC,UGameViewportClient& View)
    {
        Player=&PC;
        Viewport=&View;
        Surface=View.Viewport;
        Window=View.GetWindow();
        Deadline=FPlatformTime::Seconds()+50.;
        Markers.Watch(0);
        IModularFeatures::Get().RegisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
        FPlayerAxisTrace::Observed().AddRaw(this,&FObserveTreePresentation::Raw);
        FCombatInputTrace::Observed().AddRaw(this,&FObserveTreePresentation::Slash);
        FViewSwitchTrace::Observed().AddRaw(this,&FObserveTreePresentation::Switch);
        View.OnDrawn().AddRaw(this,&FObserveTreePresentation::OnDrawn);
    }
public:
    FObserveTreePresentation(FAutomationTestBase& In,AExperimentWorldDirector& D) :Test(In),Director(&D) {}
    ~FObserveTreePresentation()
    {
        if (!Deadline) return;
        if (Viewport.IsValid()) Viewport->OnDrawn().RemoveAll(this);
        FViewSwitchTrace::Observed().RemoveAll(this);
        FCombatInputTrace::Observed().RemoveAll(this);
        FPlayerAxisTrace::Observed().RemoveAll(this);
        Probe.Reset();
        Release();
        IModularFeatures::Get().UnregisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
    }

    bool Update() override
    {
        if (Test.HasAnyErrors()) return true;
        if (Failure) return Fail(Failure);
        auto* D=Director.Get();
        auto* World=D ? D->GetWorld() : nullptr;
        auto* PC=World ? Cast<AExperimentPlayerController>(World->GetFirstPlayerController()) : nullptr;
        auto* View=World ? World->GetGameViewport() : nullptr;
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        if (!View || !View->Viewport || !View->GetWindow() || !Hero || !D->GetGameInstance())
            return Fail(TEXT("Lost town player or viewport"));
        if (!Deadline) Attach(*PC,*View);
        auto* Host=D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* Nav=D->GetWorldNavigation();
        auto* Combat=D->GetCombatWorld();
        auto* Forest=D->GetForest();
        auto* Tree=Forest ? Cast<ATreeMaterialActor>(Forest->FindMaterialActor(1000)) : nullptr;
        if (Player.Get()!=PC || Viewport.Get()!=View || View->Viewport!=Surface || !Window.IsValid() ||
            FPlatformTime::Seconds()>Deadline || !Host || !Host->View() || !Nav || !Combat || !D->GetEnvironment() ||
            !IsValid(Tree) || !Tree->Geometry()) return Fail(TEXT("Town tree probe timed out or lost a binding"));
        const auto State=Host->View().GetValue();
        const auto& Era=D->GetEnvironment()->ReadEnvironment();
        const auto& Material=Tree->CaptureMaterial();
        const auto Key=Hero->PlayerMovement()->GetMotionKey();
        if (State.phase!=experiment::ExperimentPhase::Revisit || !State.magicUsed || State.swordUsed ||
            !Host->IsCurrentBinding(D,Key.Run) || State.recoveryGeneration!=Key.RecoveryGeneration ||
            Host->LockedRescueMethod(D,Key.Run)!=experiment::RescueMethod::Magic ||
            Era.Lease.Epoch!=2 || Era.Clock.rainEvents || Era.Clock.schedule!=experiment::RainSchedule::None ||
            (InitialNav && (Key!=Binding || Nav->GetBinding()!=Chart)))
            return Fail(TEXT("Expected the same rain-free town after magic rescue"));

        if (A.Sent && !A.Frame && GFrameCounter==Before.GameFrame) return false;
        if (Held.IsValid()) Release();
        if (!Strikes.IsEmpty() && !Track(*Tree,*Nav)) return Fail(TEXT("Missing committed cut, log or mapped collision"));
        if (A.Sent && !A.bRecorded)
        {
            if (!A.Frame) return Fail(TEXT("Input did not produce the next game draw"));
            if (A.Kind==EShot::Repeat) A.bRecorded=true;
            else
            {
                if (GFrameCounter<A.Frame+6) return false;
                const auto Pair=Markers.Read();
                if (!Pair.End || Pixels.Pending()) return false;
                Record(Pair);
                if (Pair.Starts!=1 || Pair.Ends!=1 || Pair.Begin<A.Drawn || Pair.End<Pair.Begin ||
                    A.Drawn<A.Edge.Applied) return Fail(TEXT("Ambiguous tree input Present interval"));
                if (Probe && !Probe->Record(Test,1)) return true;
                Probe.Reset();
                if (!Pixels.Record(Test,A.Kind==EShot::Switch ? 2 : 1,A.Edge.Input.inputId,A.Frame)) return true;
            }
        }
        if (A.Kind==EShot::Switch && A.bRecorded) return Finish(*Nav,*Tree);
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        if (!PC->HasGameplayControl() || !Host->AllowsGameplay() || !Hero->CanPlay() ||
            !Hero->PlayerMovement()->IsMotionGrounded() || !Camera || !Camera->GetFinalAim() ||
            Camera->GetFinalAim()->GameFrame!=GFrameCounter || !CanRenderWorld(*View))
        {
            Release();
            Stable=0;
            if (Pixels.WantsBaseline()) return Fail(TEXT("Control was interrupted at the planned tree baseline"));
            return false;
        }
        if (!InitialNav)
        {
            const auto* Config=Hero->GetPlayerConfig();
            for (const auto& Mapping:Config->Gameplay->GetMappings())
                if (!Mapping.Key.IsGamepadKey() && Mapping.Action==Config->Action(TEXT("Horizontal")))
                    { Swing=Mapping.Key; break; }
            Binding=Key;
            Chart=Nav->GetBinding();
            Initial=Material.Key;
            Lineage=Material.Wood.lineage;
            InitialNav=Nav->GetPublishedRevision();
            if (!InitialNav) return false;
            if (!Swing.IsValid() || Initial.entity!=1000 || Lineage!=Initial.entity || !Material.Wood.cuts.empty() ||
                Material.Wood.kind!=ETimber::Standing || !Tree->Geometry()->ValidateStagedBody(true) ||
                Chart.Run!=Key.Run || Chart.WorldGeneration!=Key.RecoveryGeneration ||
                Chart.SpatialRevision!=Key.SpatialRevision || !Mapped(*Tree))
                return Fail(TEXT("Expected an uncut tree on the active town navigation chart"));
        }
        const auto* Weapon=Combat->FindWeapon(Key);
        if (!IsValid(Weapon) || !Hero->ConsumeAttack.IsBoundToObject(Combat) || !Combat->IsCombatReady())
            return Fail(TEXT("Town weapon lost its combat binding"));
        const auto& Aim=*Camera->GetFinalAim();
        if (Aim.bFirstPerson || Aim.Binding!=Binding) return Fail(TEXT("Expected a third-person approach"));
        if (Strikes.IsEmpty())
        {
            // Same approach as TownCut. Walk into range of the far side of the
            // trunk, then stop steering before timing any sword presses.
            const auto To=FVector::VectorPlaneProject(Tree->GetActorLocation()-Hero->GetActorLocation(),
                Hero->GetActorUpVector());
            if (Stable<3)
            {
                PC->SetControlRotation(To.Rotation());
                if (To.Size()>122.)
                {
                    if (!bWalking) SetDown(EKeys::W,true);
                    bWalking=true;
                    return false;
                }
                Release();
                if (Hero->GetVelocity().IsNearlyZero(.01) && Hero->GetPendingMovementInputVector().IsNearlyZero() &&
                    Aim.Direction.Dot(To.GetSafeNormal())>.9999) ++Stable;
                else Stable=0;
                return false;
            }
            if (Material.Key!=Initial || !Material.Wood.cuts.empty() || Weapon->ReadWeapon().Swing)
                return Fail(TEXT("Unexpected cut or active sword before first press"));
            Press(EShot::First,Aim);
            if (A.Sent) NextAttack=Era.Clock.seconds+.5;
            return false;
        }
        if (SplitFrame)
        {
            if (GFrameCounter<=SplitFrame) return false;
            // Switching view is legal during sword recovery. Wait for actual
            // movement before arming pixels, then require both sampled frames.
            if (Strikes.Last().After<=Strikes.Last().Before || !Log->Motion() ||
                Log->Motion()->CaptureMotion().Mode!=ETreeMotion::Fall ||
                Log->CaptureMaterial().Key.geometryRevision!=SplitLog.geometryRevision || !Mapped(*Log.Get()))
                return Fail(TEXT("Lost the severed log before the view switch"));
            // The trunk can fall directly towards the woodcutter. Honour the
            // live character sweep and walk aside through the viewport.
            if (!bStepped && !Pixels.WantsBaseline() &&
                (bStepping || Log->Motion()->CaptureMotion().Block==ETreeBlock::Character))
            {
                if (!bStepping)
                {
                    SidestepStart=Hero->GetActorLocation();
                    SetDown(EKeys::D,true);
                    bStepping=true;
                }
                const double Travel=FVector::Distance(SidestepStart,Hero->GetActorLocation());
                if (Travel<145.) return false;
                Release();
                bStepped=true;
                Test.AddInfo(FString::Printf(TEXT("Log clearance by D key, travel=%.2f cm frame=%llu"),
                    Travel,uint64(GFrameCounter)));
                return false;
            }
            if (!Pixels.WantsBaseline() && !Moving(false,true)) return false;
            Press(EShot::Switch,Aim);
            return false;
        }
        if (Weapon->ReadWeapon().Swing) return false;
        if (Strikes.Last().After<=Strikes.Last().Before)
            return Fail(TEXT("Completed horizontal stroke did not advance this cut"));
        if (!CutNav)
        {
            const auto Revision=Nav->GetPublishedRevision();
            if (!Revision || Revision<=InitialNav) return false;
            if (!Tree->Geometry()->ValidateStagedBody(true)) return Fail(TEXT("First cut lacks live collision"));
            CutNav=Revision;
        }
        if (Strikes.Num()>=8) return Fail(TEXT("No sever after eight legal presses"));
        if (Era.Clock.seconds>=NextAttack)
        {
            Press(EShot::Repeat,Aim);
            NextAttack=Era.Clock.seconds+.5;
        }
        return false;
    }
};

bool QueueTreeProbe(FAutomationTestBase& Test)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || World->WorldType!=EWorldType::Game || !World->GetGameViewport()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            if (!QueueMagicRescueVictory(Test,**It)) return false;
            ADD_LATENT_AUTOMATION_COMMAND(FObserveTreePresentation(Test,**It));
            return true;
        }
    }
    Test.AddError(TEXT("Requires a normal windowed rescue world"));
    return false;
}
