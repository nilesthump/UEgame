// Natural rescue clock only. Staying at spawn leaves the rescue unresolved.
// This case does not require a living child, a pursuit, or a busy nav worker.
class FObserveRainPresentation final : public IAutomationLatentCommand
{
    using FInput=experiment::diagnostics::InputKey;
    using FTimberKey=experiment::material::GeometryKey;
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<ATreeMaterialActor> Tree;
    TWeakPtr<SWindow> Window;
    FViewport* const Surface;
    FViewPresentMarkers& Markers=FViewPresentMarkers::Instance();
    FViewPixelCapture Pixels;
    FSphericalMotionKey Binding{};
    FSphericalNavBinding Chart{};
    FEnvironmentDriverLease Lease{};
    FTimberKey Initial{},Thin{};
    experiment::EnvironmentRegionId Origin{};
    FKey Button;
    FInput Hold{},Release{};
    FViewSwitchTrace Switch{};
    FPlayerAimFrame Before{};
    uint64 HoldFrame{},ReleaseFrame{},Action{},Projectile{},Step{},IgniteFrame{},RainFrame{},ThinFrame{};
    uint64 IgniteMs{},RainMs{},ThinMs{},BaseMs{},DrawMs{},InitialRadius{},ThinRadius{},InitialNav{};
    uint64 Expected{},Control{},DispatchFrame{},Sent{},AppliedFrame{},Drawn{},Frame{},Serial{};
    int32 Notifications{};
    bool bHeld{},bQueued{},bSettled{},bSwitchDown{},bActive{},bPending{},bRecorded{};
    double Now{},HeldAt{};
    const double Deadline=FPlatformTime::Seconds()+390.;
    const TCHAR* Failure=nullptr;

    void Send(FKey Key,bool bDown)
    {
        const auto Event=FInputKeyEventArgs::CreateSimulated(Key,bDown ? IE_Pressed : IE_Released,
            bDown ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,Surface);
        Expected=Event.EventTimestamp;
        DispatchFrame=GFrameCounter;
        Control=0;
        Viewport->InputKey(Event);
        if (!Control && !Failure) Failure=TEXT("Missing raw input");
    }
    void Raw(AExperimentPlayerController& PC,const FPlayerAxisTrace& E)
    {
        if (Failure || Player.Get()!=&PC || !Expected || Frame || (!Sent && bSettled)) return;
        if (E.Point==FPlayerAxisTrace::EPoint::MoveAxis && E.Value.IsZero()) return;
        const auto* Value=E.Raw;
        if (Control || !E.Epoch || E.Point!=FPlayerAxisTrace::EPoint::Raw || !Value ||
            !Value->IsSimulatedInput() || Value->EventTimestamp!=Expected || Value->Viewport!=Surface ||
            Value->InputDevice!=FInputDeviceId::CreateFromInternalId(0) || DispatchFrame!=GFrameCounter ||
            Value->Key!=(Sent ? EKeys::V : Button) || Value->Event!=((Sent || bHeld) ? IE_Pressed : IE_Released) ||
            Value->AmountDepressed!=((Sent || bHeld) ? 1.f : 0.f))
            Failure=TEXT("Interrupted or mixed rain input");
        Control=E.Epoch;
    }
    bool Accept(const FInput& K,uint64 Received) const
    {
        return Expected && Expected==Received && Control && K.controlEpoch==Control && K.inputId &&
            K.run==Binding.Run && K.recoveryGeneration==Binding.RecoveryGeneration &&
            GFrameCounter==DispatchFrame+1;
    }
    void Fire(AExperimentPlayerController& PC,const FCombatInputTrace& E)
    {
        if (Failure || Player.Get()!=&PC) return;
        if (Sent || E.Button!=Button || E.Attack!=EPlayerAttack::Fireball || E.bPressed!=bHeld ||
            !Accept(E.Input,E.Received) || E.bPressed!=PC.IsAiming(EPlayerAttack::Fireball) ||
            (E.bPressed ? HoldFrame!=0 : (!HoldFrame || ReleaseFrame || Hold.controlEpoch!=Control ||
                Hold.inputId>=E.Input.inputId || HoldFrame>=GFrameCounter)))
        {
            Failure=TEXT("Unexpected fireball press or release");
            return;
        }
        (E.bPressed ? Hold : Release)=E.Input;
        (E.bPressed ? HoldFrame : ReleaseFrame)=GFrameCounter;
    }
    void Combat(UExperimentCombatWorldComponent& World,const FCombatPresentationTrace& E)
    {
        if (Failure || !Director.IsValid() || Director->GetCombatWorld()!=&World) return;
        using Stage=FCombatPresentationTrace::EStage;
        if (E.Stage==Stage::Settled)
        {
            if (!ReleaseFrame || bSettled) return;
            bSettled=E.bCommitted && Step && Step==E.Step && GFrameCounter==ReleaseFrame;
            if (!bSettled) Failure=TEXT("Fireball did not commit on its release frame");
            return;
        }
        if (bSettled || !ReleaseFrame || GFrameCounter!=ReleaseFrame || !E.Intent ||
            E.Intent->Input!=Release || E.Intent->Attack!=EPlayerAttack::Fireball ||
            E.Intent->ReceivedCycles!=Expected || E.Intent->Aim.Binding!=Binding ||
            E.Intent->Aim.GameFrame!=ReleaseFrame || E.Intent->Aim.bFirstPerson)
        {
            Failure=TEXT("Unexpected combat execution during rain setup");
            return;
        }
        if (E.Stage==Stage::Queued && !bQueued) { bQueued=true; return; }
        const auto* Ball=Cast<AExperimentProjectile>(E.Actor);
        if (E.Stage!=Stage::Created || !bQueued || Step || !E.Step || !E.Entity || !E.Action.serial ||
            E.Action.source!=FCombatDataMapper::ToCore(Binding) || !IsValid(Ball) ||
            Ball->ReadFlight().Move!=experiment::CombatMove::Fireball || Ball->ReadFlight().bEnded ||
            Ball->ReadFlight().Action!=E.Action || Ball->ReadFlight().Entity!=E.Entity ||
            Ball->ReadFlight().SpatialRevision!=Binding.SpatialRevision)
        {
            Failure=TEXT("No unique player fireball for this input");
            return;
        }
        Step=E.Step;
        Action=E.Action.serial;
        Projectile=E.Entity;
    }
    void Applied(AExperimentPlayerController& PC,const FViewSwitchTrace& E)
    {
        if (Failure || Player.Get()!=&PC) return;
        Switch=E;
        AppliedFrame=GFrameCounter;
        if (++Notifications!=1 || !Sent || !Accept(E.Input,E.Received) || E.Input.inputId<=Release.inputId ||
            Before.GameFrame!=DispatchFrame || E.ViewRevision!=Before.ViewRevision+1 ||
            E.Received<Sent || E.Entered<E.Received || E.Applied<E.Entered)
            Failure=TEXT("Unexpected rain view switch");
    }

    static uint64 RadiusUm(const FTreeMaterialState& M)
    {
        return M.Wood.outline.empty() ? 0 : uint64(FMath::Abs(M.Wood.outline.front().x)*1.e6+.5);
    }
    bool Mapped(const USphericalNavigationComponent& Nav,const FTimberKey& K) const
    {
        const auto* Body=Tree->Geometry();
        return IsValid(Body) && Body->CollisionSnapshot().Revision==K.geometryRevision &&
            Body->IsQueryCollisionEnabled() && Body->GetComponentTransform().Equals(Tree->GetActorTransform()) &&
            Nav.GetBinding()==Chart && Nav.MatchesObstacle(K.entity,K.generation,K.geometryRevision,K.poseRevision);
    }
    // A thinning transaction replaces region IDs. Follow the retained origin
    // of the ignited wood through the committed environment and geometry pair.
    const experiment::EnvironmentFuel* Fuel(const FEnvironmentRuntime& Era,const FTimberKey& K) const
    {
        if (Era.Materials.size()!=Era.Bindings.size()) return nullptr;
        for (size_t I=0;I<Era.Materials.size();++I)
        {
            const auto& B=Era.Bindings[I];
            const auto& F=Era.Materials[I];
            if (B.Key==K && B.Origin==Origin && F.kind==experiment::FuelKind::Wood &&
                F.id.lineage==Initial.entity && Tree->CaptureMaterial().RegionIds.Contains(F.id.region)) return &F;
        }
        return nullptr;
    }
    bool Burning(const FEnvironmentRuntime& Era,const USphericalNavigationComponent& Nav) const
    {
        if (Era.Lease!=Lease || Era.Mode!=EEnvironmentMode::Live ||
            Era.Clock.schedule!=experiment::RainSchedule::Rescue || Era.Clock.rainEvents!=1 ||
            Era.Clock.seconds<180. || Era.Clock.seconds>=300. || !Tree.IsValid()) return false;
        const auto& M=Tree->CaptureMaterial();
        const auto* F=Fuel(Era,Thin);
        return M.Key==Thin && M.Wood.kind==experiment::TimberKind::Standing && M.Wood.cuts.empty() &&
            M.Wood.lineage==Initial.entity && RadiusUm(M)==ThinRadius && F && F->intensity>0 &&
            F->source==experiment::IgnitionSource::Fireball && F->charred>0 && F->wetness==1. &&
            F->remaining>0 && F->remaining<F->capacity && Mapped(Nav,Thin);
    }

    void OnDrawn()
    {
        if (Failure || Frame || (!Sent && !Pixels.WantsBaseline())) return;
        const auto* PC=Player.Get();
        auto* View=Viewport.Get();
        const auto* Camera=PC ? Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager) : nullptr;
        const auto* D=Director.Get();
        const auto* Nav=D ? D->GetWorldNavigation() : nullptr;
        const auto* Env=D ? D->GetEnvironment() : nullptr;
        if (!View || !Nav || !Env || !Camera || !Camera->GetFinalAim() || !PC->HasGameplayControl() ||
            !SingleView(*View,*PC,*Camera->GetFinalAim(),Window,Surface))
        {
            Failure=TEXT("Missing unique rendered rain viewport");
            return;
        }
        if (!Sent) { Pixels.OnDrawn(*View,false,Failure); return; }
        const auto& Aim=*Camera->GetFinalAim();
        const auto& Era=Env->ReadEnvironment();
        if (Notifications!=1 || GFrameCounter!=AppliedFrame || !Aim.bFirstPerson || Aim.Binding!=Binding ||
            Aim.ViewSerial<=Before.ViewSerial || Aim.ViewRevision!=Switch.ViewRevision ||
            Aim.Origin.Equals(Before.Origin,1.) || !Burning(Era,*Nav))
        {
            Failure=TEXT("Missing first changed view with continuing rain and fire");
            return;
        }
        Frame=GFrameCounter;
        Drawn=FPlatformTime::Cycles64();
        Serial=Aim.ViewSerial;
        DrawMs=uint64(Era.Clock.seconds*1000.);
        bActive=IsProbeWindowActive(Window);
        Markers.Watch(Frame);
        Pixels.OnDrawn(*View,true,Failure);
        // The pixel baseline may use the tick after the geometry commit.
        // Recast can already have published at the subsequent changed draw.
        const auto Status=Nav->GetBuildStatus();
        bPending=Status==ESphericalNavResult::PendingBuild;
        if (DrawMs<=BaseMs || (!bPending && Status!=ESphericalNavResult::Ready))
            Failure=TEXT("Rain clock stalled or navigation invalid on the first draw");
    }

    void RecordView(const FPresentBracket& P)
    {
        bRecorded=true;
        const auto& K=Switch.Input;
        Test.AddInfo(FString::Printf(TEXT("ViewProbe Sample=1 PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
            TEXT("Sent=%llu Received=%llu Entered=%llu Applied=%llu Revision=%llu Frame=%llu Drawn=%llu ")
            TEXT("BeginQpc=%llu EndQpc=%llu Starts=%d Ends=%d Notifications=%d Expected=%llu Active=%d ")
            TEXT("Kind=11 Views=1 Windows=1 InputFrame=%llu EnteredFrame=%llu AppliedFrame=%llu Serial=%llu"),
            FPlatformProcess::GetCurrentProcessId(),K.run,K.recoveryGeneration,K.controlEpoch,K.inputId,
            Sent,Switch.Received,Switch.Entered,Switch.Applied,Switch.ViewRevision,Frame,Drawn,
            P.Begin,P.End,P.Starts,P.Ends,Notifications,Expected,int32(bActive),
            Before.GameFrame,AppliedFrame,AppliedFrame,Serial));
    }
    bool Fail(const TCHAR* Why)
    {
        if (Sent && !bRecorded) RecordView(Markers.Read());
        const auto* Nav=Director.IsValid() ? Director->GetWorldNavigation() : nullptr;
        Test.AddError(FString::Printf(TEXT("Rain case frame=%llu clock=%.6f hold=%llu release=%llu projectile=%llu ")
            TEXT("settled=%d ignite=%llu rain=%llu thin=%llu geometry=%llu nav=%d input=%llu draw=%llu: %s"),
            uint64(GFrameCounter),Now,HoldFrame,ReleaseFrame,Projectile,int32(bSettled),IgniteFrame,RainFrame,
            ThinFrame,Tree.IsValid() ? Tree->CaptureMaterial().Key.geometryRevision : uint64(0),
            Nav ? int32(Nav->GetBuildStatus()) : -1,Switch.Input.inputId,Frame,Why));
        return true;
    }
    bool Finish(const FEnvironmentRuntime& Era,const USphericalNavigationComponent& Nav)
    {
        if (!Frame) return GFrameCounter>DispatchFrame ? Fail(TEXT("No next-frame rain draw")) : false;
        if (bSwitchDown)
        {
            bSwitchDown=false;
            SendRelease(EKeys::V);
        }
        if (!bRecorded)
        {
            if (GFrameCounter<Frame+6) return false;
            const auto P=Markers.Read();
            if (!P.End || Pixels.Pending()) return false;
            RecordView(P);
            if (P.Starts!=1 || P.Ends!=1 || P.Begin<Drawn || P.End<P.Begin || Drawn<Switch.Applied)
                return Fail(TEXT("Ambiguous rain Present interval"));
            if (!Pixels.Record(Test,1,Switch.Input.inputId,Frame)) return true;
        }
        const uint64 Published=Nav.GetPublishedRevision();
        if (!Published) return false;
        if (Published<=InitialNav || !Burning(Era,Nav) || !Tree->Geometry()->ValidateStagedBody(true))
            return Fail(TEXT("Thinned collision failed to publish in the live rain"));
        const auto& K=Switch.Input;
        Test.AddInfo(FString::Printf(TEXT("RainProbe PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu Frame=%llu ")
            TEXT("Binding=%llu Spatial=%llu Epoch=%llu Entity=%llu EntityGeneration=%llu ")
            TEXT("HoldInput=%llu ReleaseInput=%llu Action=%llu Projectile=%llu HoldFrame=%llu ReleaseFrame=%llu ")
            TEXT("IgniteFrame=%llu RainFrame=%llu ThinFrame=%llu IgniteMs=%llu RainMs=%llu ThinMs=%llu ")
            TEXT("BaseMs=%llu DrawMs=%llu InitialRadiusUm=%llu ThinRadiusUm=%llu InitialGeometry=%llu ")
            TEXT("ThinGeometry=%llu InitialNav=%llu PrePending=1 Pending=%d FinalFrame=%llu FinalNav=%llu"),
            FPlatformProcess::GetCurrentProcessId(),K.run,K.recoveryGeneration,K.controlEpoch,K.inputId,Frame,
            Binding.BindingRevision,Binding.SpatialRevision,Lease.Epoch,Initial.entity,Initial.generation,
            Hold.inputId,Release.inputId,Action,Projectile,HoldFrame,ReleaseFrame,IgniteFrame,RainFrame,ThinFrame,
            IgniteMs,RainMs,ThinMs,BaseMs,DrawMs,InitialRadius,ThinRadius,Initial.geometryRevision,
            Thin.geometryRevision,InitialNav,int32(bPending),uint64(GFrameCounter),Published));
        return true;
    }
    void SendRelease(FKey Key)
    {
        auto* View=Viewport.Get();
        if (View && Surface && View->Viewport==Surface)
            View->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f,0,
                FInputDeviceId::CreateFromInternalId(0),false,Surface));
    }

public:
    FObserveRainPresentation(FAutomationTestBase& In,AExperimentWorldDirector& D,
        AExperimentPlayerController& PC,UGameViewportClient& View)
        : Test(In),Director(&D),Player(&PC),Viewport(&View),Window(View.GetWindow()),Surface(View.Viewport) {}
    ~FObserveRainPresentation()
    {
        if (Viewport.IsValid()) Viewport->OnDrawn().RemoveAll(this);
        FViewSwitchTrace::Observed().RemoveAll(this);
        FCombatPresentationTrace::Observed().RemoveAll(this);
        FCombatInputTrace::Observed().RemoveAll(this);
        FPlayerAxisTrace::Observed().RemoveAll(this);
        if (Player.IsValid() && (bHeld || (HoldFrame && !bSettled)))
            Player->InterruptPlayerInput(EPlayerInterruption::Focus);
        if (bHeld) SendRelease(Button);
        if (bSwitchDown) SendRelease(EKeys::V);
        if (InitialNav)
            IModularFeatures::Get().UnregisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
    }

    bool Update() override
    {
        if (Test.HasAnyErrors()) return true;
        if (Failure) return Fail(Failure);
        auto* D=Director.Get();
        auto* PC=Player.Get();
        auto* View=Viewport.Get();
        auto* World=D ? D->GetWorld() : nullptr;
        auto* Host=World && D->GetGameInstance() ? D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>() : nullptr;
        auto* Env=D ? D->GetEnvironment() : nullptr;
        if (FPlatformTime::Seconds()>Deadline || !Host || !Env || !PC || !View || View->Viewport!=Surface ||
            World->GetFirstPlayerController()!=PC || World->GetGameViewport()!=View || !Window.IsValid())
            return Fail(TEXT("Lost normal game world or exceeded natural rain deadline"));
        const auto& Era=Env->ReadEnvironment();
        Now=Era.Clock.seconds;
        if (!InitialNav && Now<174.) return false;
        auto* Hero=Cast<AExperimentCharacter>(PC->GetPawn());
        auto* Nav=D->GetWorldNavigation();
        auto* Forest=D->GetForest();
        auto* Target=Forest ? Cast<ATreeMaterialActor>(Forest->FindMaterialActor(1000)) : nullptr;
        auto* Battle=D->GetCombatWorld();
        const auto State=Host->View();
        if (!State || !Hero || !Nav || !Battle || !IsValid(Target) || !Target->Geometry() ||
            State->phase!=experiment::ExperimentPhase::Rescue || State->threatDiscoveredAt || State->firstAttackAt ||
            !Host->IsCurrentBinding(D,State->runId) || !Env->IsEnvironmentReady() || Env->GetForest()!=Forest ||
            Era.Mode!=EEnvironmentMode::Live || Era.Lease.Run!=State->runId || Era.Lease.Recovery!=State->recoveryGeneration ||
            Era.Lease.Epoch!=1 || Era.Clock.schedule!=experiment::RainSchedule::Rescue || Now>=300. ||
            !Hero->ConsumeAttack.IsBoundToObject(Battle))
            return Fail(TEXT("Expected the live, undiscovered rescue at spawn"));
        const auto Key=Hero->PlayerMovement()->GetMotionKey();
        const auto& M=Target->CaptureMaterial();
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        const bool bPlayable=PC->HasGameplayControl() && Host->AllowsGameplay() && Hero->CanPlay() &&
            Hero->PlayerMovement()->IsMotionGrounded() && Hero->GetVelocity().IsNearlyZero(.01) &&
            Camera && Camera->GetFinalAim() && Camera->GetFinalAim()->Binding==Key &&
            Camera->GetFinalAim()->GameFrame==GFrameCounter && CanRenderWorld(*View);
        if (!InitialNav)
        {
            if (Now>=179.) return Fail(TEXT("Missed pre-rain fireball setup"));
            if (!bPlayable || !Nav->GetPublishedRevision()) return false;
            Tree=Target;
            Initial=M.Key;
            InitialRadius=RadiusUm(M);
            Binding=Key;
            Lease=Era.Lease;
            Chart=Nav->GetBinding();
            if (M.Wood.kind!=experiment::TimberKind::Standing || M.Wood.lineage!=1000 ||
                !M.Wood.cuts.empty() || M.RegionIds.Num()!=1 || Initial.entity!=1000 || Initial.generation!=1 ||
                !Initial.geometryRevision || !InitialRadius || Era.Clock.rainEvents || Key.Run!=Lease.Run ||
                Key.RecoveryGeneration!=Lease.Recovery || Chart.Run!=Key.Run ||
                Chart.WorldGeneration!=Key.RecoveryGeneration || Chart.SpatialRevision!=Key.SpatialRevision ||
                !Mapped(*Nav,Initial) || !Target->Geometry()->ValidateStagedBody(true))
                return Fail(TEXT("Missing intact standing wood and navigation before ignition"));
            Origin={Initial.entity,M.RegionIds[0]};
            const auto* Dry=Fuel(Era,Initial);
            const auto* Config=Hero->GetPlayerConfig();
            if (!Dry || Dry->intensity || Dry->charred || Dry->wetness || !Config || !Config->Gameplay)
                return Fail(TEXT("Expected a dry, unburnt tree and normal gameplay bindings"));
            for (const auto& Map:Config->Gameplay->GetMappings())
                if (!Map.Key.IsGamepadKey() && Map.Action==Config->Action(TEXT("Fireball")))
                    { Button=Map.Key; break; }
            if (!Button.IsValid()) return Fail(TEXT("No mapped fireball"));
            InitialNav=Nav->GetPublishedRevision();
            Markers.Watch(0);
            IModularFeatures::Get().RegisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
            FPlayerAxisTrace::Observed().AddRaw(this,&FObserveRainPresentation::Raw);
            FCombatInputTrace::Observed().AddRaw(this,&FObserveRainPresentation::Fire);
            FCombatPresentationTrace::Observed().AddRaw(this,&FObserveRainPresentation::Combat);
            FViewSwitchTrace::Observed().AddRaw(this,&FObserveRainPresentation::Applied);
            View->OnDrawn().AddRaw(this,&FObserveRainPresentation::OnDrawn);
        }
        if (Binding!=Key || Lease!=Era.Lease || Tree.Get()!=Target || Nav->GetBinding()!=Chart ||
            M.Key.entity!=Initial.entity || M.Key.generation!=Initial.generation ||
            M.Key.poseRevision!=Initial.poseRevision || M.Wood.lineage!=Initial.entity ||
            M.Wood.kind!=experiment::TimberKind::Standing || !M.Wood.cuts.empty())
            return Fail(TEXT("Rescue, navigation or tree identity changed"));
        if (Sent) return Finish(Era,*Nav);

        const uint64 Ms=uint64(Now*1000.);
        if (!IgniteFrame)
        {
            const auto* F=Fuel(Era,Initial);
            if (!F || M.Key!=Initial || Era.Clock.rainEvents || Ms>=180000 || F->wetness)
                return Fail(TEXT("Tree not ignited before natural rain"));
            if (F->intensity>0)
            {
                if (!bSettled || GFrameCounter<=ReleaseFrame || F->source!=experiment::IgnitionSource::Fireball)
                    return Fail(TEXT("No direct fireball ignition after the committed shot"));
                IgniteFrame=GFrameCounter;
                IgniteMs=Ms;
                return false;
            }
            if (bSettled) return false;
            if (!bPlayable || !Battle->IsCombatReady())
                return Expected ? Fail(TEXT("Control interrupted during fireball gesture")) : false;
            const auto& Aim=*Camera->GetFinalAim();
            const auto To=FVector::VectorPlaneProject(Target->GetActorLocation()-Hero->GetActorLocation(),
                Hero->GetActorUpVector()).GetSafeNormal();
            if (Aim.bFirstPerson || To.IsNearlyZero() || PC->IsAiming(EPlayerAttack::Rock))
                return Fail(TEXT("Expected third-person setup at spawn"));
            if (!Expected)
            {
                PC->SetControlRotation(To.Rotation());
                if (Now<175. || Aim.Direction.Dot(To)<.9999) return false;
                if (PC->IsAiming(EPlayerAttack::Fireball)) return Fail(TEXT("Unexpected held fireball"));
                HeldAt=Now;
                bHeld=true;
                Send(Button,true);
                return false;
            }
            if (GFrameCounter<=DispatchFrame) return false;
            if (!bHeld || !HoldFrame || !PC->IsAiming(EPlayerAttack::Fireball) || Aim.Direction.Dot(To)<.9999)
                return Fail(TEXT("Fireball aim or release was rejected"));
            if (Now>=HeldAt+.25)
            {
                bHeld=false;
                Send(Button,false);
            }
            return false;
        }
        if (!RainFrame)
        {
            const auto* F=Fuel(Era,Initial);
            if (!F || M.Key!=Initial || F->intensity<=0 || F->source!=experiment::IgnitionSource::Fireball)
                return Fail(TEXT("Lost the ignited trunk before rain"));
            if (!Era.Clock.rainEvents) return false;
            if (Era.Clock.rainEvents!=1 || Ms<180000 || F->wetness!=1. || GFrameCounter<=IgniteFrame)
                return Fail(TEXT("Missing natural rain on burning wood"));
            RainFrame=GFrameCounter;
            RainMs=Ms;
            return false;
        }
        if (!ThinFrame)
        {
            if (M.Key.geometryRevision==Initial.geometryRevision) return false;
            ThinFrame=GFrameCounter;
            ThinMs=Ms;
            Thin=M.Key;
            ThinRadius=RadiusUm(M);
            if (ThinFrame<=RainFrame || ThinMs<=RainMs || Thin.geometryRevision<=Initial.geometryRevision ||
                !ThinRadius || ThinRadius>=InitialRadius || !Target->Geometry()->ValidateStagedBody(true))
                return Fail(TEXT("Missing real post-rain thinning and collision"));
        }
        if (!bPlayable || !Burning(Era,*Nav) || Nav->GetBuildStatus()!=ESphericalNavResult::PendingBuild ||
            Camera->GetFinalAim()->bFirstPerson || PC->IsAiming(EPlayerAttack::Fireball) ||
            PC->IsAiming(EPlayerAttack::Rock) || Ms<ThinMs ||
            !SingleView(*View,*PC,*Camera->GetFinalAim(),Window,Surface))
            return Fail(TEXT("No switch baseline with live rain, fire and pending navigation"));
        if (!Pixels.BeforeInput(Camera->GetFinalAim()->GameFrame,Failure)) return false;
        Before=*Camera->GetFinalAim();
        BaseMs=Ms;
        bSwitchDown=true;
        Sent=FPlatformTime::Cycles64();
        Send(EKeys::V,true);
        return false;
    }
};

bool QueueRainProbe(FAutomationTestBase& Test)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        auto* View=World ? World->GetGameViewport() : nullptr;
        auto* PC=World ? Cast<AExperimentPlayerController>(World->GetFirstPlayerController()) : nullptr;
        if (!PC || World->WorldType!=EWorldType::Game || !View || !View->Viewport || !View->GetWindow()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FObserveRainPresentation(Test,**It,*PC,*View));
            return true;
        }
    }
    Test.AddError(TEXT("Requires a normal windowed rescue world"));
    return false;
}
