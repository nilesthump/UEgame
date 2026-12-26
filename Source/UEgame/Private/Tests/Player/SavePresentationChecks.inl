// Normal checkpoint pump, then the first V tap in the reopened game.
// QPC bounds describe observable gameplay closure, not a disk-write stopwatch.
class FObserveSavePresentation final : public IAutomationLatentCommand
{
    using EState=EExperimentRecoveryState;
    struct FSample
    {
        uint64 Request{},Capture{},CommitFirst{},CommitLast{},Opened{},Baseline{};
        uint64 RequestFrame{},CommitFrame{},InputFrame{},Control{},AppliedFrame{},Serial{};
        uint64 Sent{},Expected{},Frame{},Drawn{};
        int32 CommitTicks{},FrozenTicks{},PausedTicks{},Interruptions{},Raw{},Notifications{};
        FGuid Checkpoint,Commit;
        FViewSwitchTrace Trace{};
        FPlayerAimFrame Previous{};
        bool bActive{};
    } S;

    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentPlayerController> Player;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<UExperimentRecoveryCoordinator> Recovery;
    TWeakPtr<SWindow> Window;
    FViewport* const Surface;
    FViewPresentMarkers& Markers=FViewPresentMarkers::Instance();
    FViewPixelCapture Pixels;
    FSphericalMotionKey Binding{};
    TArray<FGuid,TInlineAllocator<12>> Ids;
    uint64 LastControl{},LastInput{},LastRevision{},NextFrame{};
    int32 Count{};
    const double Deadline=FPlatformTime::Seconds()+60.;
    const TCHAR* Failure=nullptr;

    bool SameRun(AExperimentPlayerController& PC,AExperimentCharacter& Hero) const
    {
        auto* Instance=PC.GetGameInstance();
        const auto* Host=Instance ? Instance->GetSubsystem<UExperimentSubsystem>() : nullptr;
        if (!Host || !Recovery.IsValid() || Host->GetRecoveryCoordinator()!=Recovery.Get() ||
            Hero.PlayerMovement()->GetMotionKey()!=Binding) return false;
        const auto State=Host->View();
        return State && State->phase==experiment::ExperimentPhase::Rescue &&
            State->runId==Binding.Run && State->recoveryGeneration==Binding.RecoveryGeneration;
    }

    // A checkpoint starts synchronously. Only the director ticks the real
    // coordinator. Observe both sides of each world tick, including retries.
    void ObserveSave(UWorld* World,bool bEnd)
    {
        auto* PC=Player.Get();
        if (!PC || PC->GetWorld()!=World || Failure || !S.Request || S.Opened) return;
        auto* Hero=Cast<AExperimentCharacter>(PC->GetPawn());
        if (!Hero || !SameRun(*PC,*Hero))
        {
            Failure=TEXT("Save changed recovery coordinator, run or player binding");
            return;
        }
        auto* Save=Recovery.Get();
        const auto Phase=Save->GetState();
        const bool bFrozen=Hero->GetCheckpointParticipant().IsFrozen();
        const bool bPlaying=PC->HasGameplayControl();
        if (bEnd && World->IsPaused()) ++S.PausedTicks;
        if (Phase==EState::Idle)
        {
            // PumpCommit reopens only after re-reading and decoding the same
            // durable head. Restoration, terminal and fault paths are excluded.
            if (!bEnd || !S.CommitLast || S.CommitTicks<2 || S.CommitTicks!=S.FrozenTicks ||
                S.CommitFrame+uint64(S.CommitTicks)!=GFrameCounter || !S.Interruptions ||
                bFrozen || !bPlaying || !Save->AllowsGameplay() || !Save->HasInitialBaseline() ||
                Save->PendingCheckpointForTest().IsValid() || Save->PendingCommitForTest().IsValid())
            {
                Failure=TEXT("No ordered commit, verified idle or reopened player controls");
                return;
            }
            S.Opened=FPlatformTime::Cycles64();
            S.InputFrame=GFrameCounter;
            return;
        }
        if (Save->AllowsGameplay() || Hero->CanPlay() || bPlaying)
        {
            Failure=TEXT("Gameplay admitted during checkpoint");
            return;
        }
        if (Phase==EState::Capture && !S.CommitFirst)
        {
            if (!S.Capture) S.Capture=FPlatformTime::Cycles64();
            return;
        }
        const auto Id=Save->PendingCheckpointForTest();
        const auto Commit=Save->PendingCommitForTest();
        if (Phase!=EState::Commit || !S.Capture || !Id.IsValid() || !Commit.IsValid() || Id==Commit ||
            !bFrozen || !PC->IsMoveInputIgnored() || !PC->IsLookInputIgnored())
        {
            Failure=TEXT("Expected a frozen ordinary checkpoint with both pending IDs");
            return;
        }
        if (!S.CommitFirst)
        {
            if (!bEnd || GFrameCounter<=S.RequestFrame || Ids.Contains(Id) || Ids.Contains(Commit))
            {
                Failure=TEXT("Missing commit transition or reused checkpoint identity");
                return;
            }
            S.Checkpoint=Id;
            S.Commit=Commit;
            S.CommitFrame=GFrameCounter;
            S.CommitFirst=FPlatformTime::Cycles64();
        }
        if (Id!=S.Checkpoint || Commit!=S.Commit)
            Failure=TEXT("Pending checkpoint or commit changed during save");
        if (bEnd)
        {
            ++S.CommitTicks;
            if (bFrozen) ++S.FrozenTicks;
        }
        else S.CommitLast=FPlatformTime::Cycles64();
    }

    void TickStart(UWorld* World,ELevelTick,float) { ObserveSave(World,false); }
    void TickEnd(UWorld* World,ELevelTick,float) { ObserveSave(World,true); }

    void ObserveRaw(AExperimentPlayerController& PC,const FPlayerAxisTrace& Event)
    {
        if (!S.Request || S.Frame || Failure || Player.Get()!=&PC) return;
        using Point=FPlayerAxisTrace::EPoint;
        if (Event.Point==Point::MoveAxis && Event.Value.IsZero()) return;
        if (Event.Point==Point::Interrupted && !S.Opened)
        {
            const uint64 Previous=S.Interruptions ? S.Control : LastControl;
            if (!Event.Epoch || (Previous && Event.Epoch!=Previous+1))
                Failure=TEXT("Lost control epoch during save");
            S.Control=Event.Epoch;
            ++S.Interruptions;
            return;
        }
        const auto* Raw=Event.Raw;
        if (!S.Sent || Event.Point!=Point::Raw || !Raw || !Raw->IsSimulatedInput() ||
            Event.Epoch!=S.Control || Raw->Viewport!=Surface || Raw->Key!=EKeys::V ||
            Raw->InputDevice!=FInputDeviceId::CreateFromInternalId(0) || GFrameCounter!=S.InputFrame ||
            S.Raw>=2 || Raw->Event!=(S.Raw ? IE_Released : IE_Pressed) ||
            Raw->AmountDepressed!=(S.Raw ? 0.f : 1.f) || (!S.Raw && Raw->EventTimestamp!=S.Expected))
        {
            Failure=TEXT("Foreign input, interruption or wrong first post-save V tap");
            return;
        }
        ++S.Raw;
    }

    void Applied(AExperimentPlayerController& PC,const FViewSwitchTrace& Value)
    {
        if (Player.Get()!=&PC || !S.Request || S.Frame || Failure) return;
        S.Trace=Value;
        S.AppliedFrame=GFrameCounter;
        if (!S.Sent || S.Raw!=2 || ++S.Notifications!=1 || Value.Received!=S.Expected ||
            Value.Input.controlEpoch!=S.Control || Value.Input.run!=Binding.Run ||
            Value.Input.recoveryGeneration!=Binding.RecoveryGeneration || Value.Input.inputId<=LastInput ||
            Value.ViewRevision!=S.Previous.ViewRevision+1 || S.InputFrame+1!=S.AppliedFrame)
            Failure=TEXT("Save switch was not the first accepted post-save input");
    }

    void OnDrawn()
    {
        if (!S.Opened || S.Frame || Failure) return;
        const auto* PC=Player.Get();
        auto* View=Viewport.Get();
        const auto* Camera=PC ? Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager) : nullptr;
        if (!View || !Camera || !Camera->GetFinalAim() || !PC->HasGameplayControl() ||
            !SingleView(*View,*PC,*Camera->GetFinalAim(),Window,Surface))
        {
            Failure=TEXT("Missing or ambiguous first post-save camera draw");
            return;
        }
        const auto& Aim=*Camera->GetFinalAim();
        if (!S.Sent)
        {
            if (S.Baseline || GFrameCounter!=S.InputFrame || Aim.Binding!=Binding ||
                (Count && Aim.ViewRevision!=LastRevision))
            {
                Failure=TEXT("Missing unique reopened baseline or changed camera during save");
                return;
            }
            S.Previous=Aim;
            S.Baseline=FPlatformTime::Cycles64();
            Pixels.OnDrawn(*View,false,Failure);
            return;
        }
        if (S.Notifications!=1 || S.AppliedFrame!=GFrameCounter || Aim.Binding!=Binding ||
            Aim.ViewRevision!=S.Trace.ViewRevision || Aim.ViewSerial<=S.Previous.ViewSerial ||
            Aim.bFirstPerson==S.Previous.bFirstPerson || Aim.Origin.Equals(S.Previous.Origin,1.))
        {
            Failure=TEXT("First draw did not show the accepted post-save camera change");
            return;
        }
        S.Frame=GFrameCounter;
        S.Serial=Aim.ViewSerial;
        S.Drawn=FPlatformTime::Cycles64();
        S.bActive=IsProbeWindowActive(Window);
        Markers.Watch(S.Frame);
        Pixels.OnDrawn(*View,true,Failure);
    }

    void Record(const FPresentBracket& Pair)
    {
        const auto& T=S.Trace;
        const auto& Key=T.Input;
        const auto High=[](FGuid Id) { return (uint64(Id.A)<<32) | uint64(Id.B); };
        const auto Low=[](FGuid Id) { return (uint64(Id.C)<<32) | uint64(Id.D); };
        Test.AddInfo(FString::Printf(TEXT("SaveProbe Sample=%d PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
            TEXT("InputFrame=%llu Frame=%llu Request=%llu Capture=%llu CommitFirst=%llu CommitLast=%llu ")
            TEXT("Opened=%llu Baseline=%llu RequestFrame=%llu CommitFrame=%llu CommitTicks=%d FrozenTicks=%d ")
            TEXT("PausedTicks=%d Interruptions=%d CheckpointHigh=%llu CheckpointLow=%llu CommitHigh=%llu CommitLow=%llu"),
            Count+1,FPlatformProcess::GetCurrentProcessId(),Binding.Run,Binding.RecoveryGeneration,S.Control,
            uint64(Key.inputId),S.InputFrame,S.Frame,S.Request,S.Capture,S.CommitFirst,S.CommitLast,S.Opened,S.Baseline,
            S.RequestFrame,S.CommitFrame,S.CommitTicks,S.FrozenTicks,S.PausedTicks,S.Interruptions,
            High(S.Checkpoint),Low(S.Checkpoint),High(S.Commit),Low(S.Commit)));
        if (!S.Sent) return;
        Test.AddInfo(FString::Printf(TEXT("ViewProbe Sample=%d PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
            TEXT("Sent=%llu Received=%llu Entered=%llu Applied=%llu Revision=%llu Frame=%llu Drawn=%llu ")
            TEXT("BeginQpc=%llu EndQpc=%llu Starts=%d Ends=%d Notifications=%d Expected=%llu Active=%d ")
            TEXT("Kind=8 Views=1 Windows=1 InputFrame=%llu EnteredFrame=%llu AppliedFrame=%llu Serial=%llu"),
            Count+1,FPlatformProcess::GetCurrentProcessId(),Key.run,Key.recoveryGeneration,Key.controlEpoch,Key.inputId,
            S.Sent,T.Received,T.Entered,T.Applied,T.ViewRevision,S.Frame,S.Drawn,Pair.Begin,Pair.End,Pair.Starts,Pair.Ends,
            S.Notifications,S.Expected,int32(S.bActive),S.InputFrame,S.AppliedFrame,S.AppliedFrame,S.Serial));
    }

    bool Fail(const TCHAR* Why)
    {
        if (S.Request) Record(Markers.Read());
        const auto* Save=Recovery.Get();
        Test.AddError(FString::Printf(TEXT("Save sample %d state=%d: %s (%s)"),Count+1,
            Save ? int32(Save->GetState()) : -1,Why,Save ? *Save->GetLastDiagnostic() : TEXT("no coordinator")));
        return true;
    }

public:
    FObserveSavePresentation(FAutomationTestBase& In,AExperimentPlayerController& PC,UGameViewportClient& View)
        :Test(In),Player(&PC),Viewport(&View),Window(View.GetWindow()),Surface(View.Viewport),NextFrame(GFrameCounter+12)
    {
        Markers.Watch(0);
        IModularFeatures::Get().RegisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
        FWorldDelegates::OnWorldTickStart.AddRaw(this,&FObserveSavePresentation::TickStart);
        FWorldDelegates::OnWorldTickEnd.AddRaw(this,&FObserveSavePresentation::TickEnd);
        FPlayerAxisTrace::Observed().AddRaw(this,&FObserveSavePresentation::ObserveRaw);
        FViewSwitchTrace::Observed().AddRaw(this,&FObserveSavePresentation::Applied);
        View.OnDrawn().AddRaw(this,&FObserveSavePresentation::OnDrawn);
    }
    ~FObserveSavePresentation()
    {
        if (Viewport.IsValid()) Viewport->OnDrawn().RemoveAll(this);
        FViewSwitchTrace::Observed().RemoveAll(this);
        FPlayerAxisTrace::Observed().RemoveAll(this);
        FWorldDelegates::OnWorldTickEnd.RemoveAll(this);
        FWorldDelegates::OnWorldTickStart.RemoveAll(this);
        IModularFeatures::Get().UnregisterModularFeature(ILatencyMarkerModule::GetModularFeatureName(),&Markers);
    }

    bool Update() override
    {
        auto* PC=Player.Get();
        auto* View=Viewport.Get();
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        if (Failure || !PC || !PC->GetGameInstance() || !View || !Surface || View->Viewport!=Surface ||
            !Window.IsValid() || FPlatformTime::Seconds()>Deadline)
            return Fail(Failure ? Failure : TEXT("Missing save world, camera or Present interval"));
        if (S.Request && (!Hero || !SameRun(*PC,*Hero))) return Fail(TEXT("Lost save binding"));
        if (S.Sent)
        {
            if (!S.Frame && GFrameCounter>S.InputFrame) return Fail(TEXT("No first post-input draw"));
            if (!S.Frame || GFrameCounter<S.Frame+6) return false;
            const auto Pair=Markers.Read();
            if (!Pair.End || Pixels.Pending()) return false;
            Record(Pair);
            const auto& T=S.Trace;
            if (!Test.TestTrue(TEXT("One frozen save, reopened baseline, ordered V switch and RHI interval"),
                S.Request<=S.Capture && S.Capture<S.CommitFirst && S.CommitFirst<=S.CommitLast &&
                S.CommitLast<S.Opened && S.Opened<=S.Baseline && S.Baseline<=S.Sent &&
                S.Sent<=S.Expected && T.Received==S.Expected && T.Entered>=T.Received &&
                T.Applied>=T.Entered && S.Drawn>=T.Applied && Pair.Starts==1 && Pair.Ends==1 &&
                Pair.Begin>=S.Drawn && Pair.End>=Pair.Begin)) return true;
            if (!Pixels.Record(Test,Count+1,T.Input.inputId,S.Frame)) return true;
            Ids.Add(S.Checkpoint);
            Ids.Add(S.Commit);
            LastControl=S.Control;
            LastInput=T.Input.inputId;
            LastRevision=T.ViewRevision;
            S={};
            NextFrame=GFrameCounter+6;
            return ++Count==6;
        }
        if (S.Request)
        {
            if (!S.Opened) return false;
            if (S.InputFrame!=GFrameCounter || !S.Baseline || !PC->HasGameplayControl() ||
                !Recovery->AllowsGameplay() || !Pixels.BeforeInput(S.InputFrame,Failure))
                return Fail(Failure ? Failure : TEXT("Missed the first legal post-save input frame"));
            S.Sent=FPlatformTime::Cycles64();
            for (bool Down:{true,false})
            {
                const auto Event=FInputKeyEventArgs::CreateSimulated(EKeys::V,Down ? IE_Pressed : IE_Released,
                    Down ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,Surface);
                if (Down) S.Expected=Event.EventTimestamp;
                View->InputKey(Event);
            }
            if (Failure || S.Raw!=2) return Fail(Failure ? Failure : TEXT("Missing raw post-save V tap"));
            return false;
        }
        const auto* Host=PC->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* Save=Host ? Host->GetRecoveryCoordinator() : nullptr;
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
        if (GFrameCounter<NextFrame || !Save || !Save->AllowsGameplay() || !CanRenderWorld(*View) ||
            !PC->HasGameplayControl() || !Hero || !Hero->CanPlay() || !Hero->PlayerMovement()->IsMotionGrounded() ||
            !Camera || !Camera->GetFinalAim() || Camera->GetFinalAim()->GameFrame!=GFrameCounter) return false;
        if (!Count)
        {
            Recovery=Save;
            Binding=Hero->PlayerMovement()->GetMotionKey();
        }
        if (!SameRun(*PC,*Hero) || Camera->GetFinalAim()->Binding!=Binding)
            return Fail(TEXT("Expected one persistent rescue run throughout the save probe"));
        // Arm optional readback now. Its sole baseline is the reopened draw,
        // so capturing pixels cannot delay the tap by an extra frame.
        Pixels.BeforeInput(GFrameCounter,Failure);
        if (Failure) return Fail(Failure);
        Markers.Watch(0);
        S.RequestFrame=GFrameCounter;
        S.Request=FPlatformTime::Cycles64();
        if (!Save->RequestCheckpoint()) return Fail(TEXT("Checkpoint request rejected"));
        ObserveSave(PC->GetWorld(),false);
        return false;
    }
};

bool QueueSaveProbe(FAutomationTestBase& Test)
{
    FString Id,UserDir;
    FGuid Token;
    if (!FParse::Value(FCommandLine::Get(),TEXT("ExperimentTestRun="),Id) ||
        !FGuid::ParseExact(Id,EGuidFormats::Digits,Token) || !Token.IsValid() ||
        !FParse::Value(FCommandLine::Get(),TEXT("UserDir="),UserDir) || UserDir.IsEmpty() ||
        !FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()),
            FPaths::ConvertRelativePathToFull(UserDir)))
    {
        Test.AddError(TEXT("Save presentation requires an isolated test run and user directory"));
        return false;
    }
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        auto* View=World ? World->GetGameViewport() : nullptr;
        if (!View || World->WorldType!=EWorldType::Game || !View->Viewport || !View->GetWindow()) continue;
        if (auto* PC=Cast<AExperimentPlayerController>(World->GetFirstPlayerController()))
        {
            ADD_LATENT_AUTOMATION_COMMAND(FObserveSavePresentation(Test,*PC,*View));
            return true;
        }
    }
    Test.AddError(TEXT("Requires a windowed persistent rescue viewport"));
    return false;
}
