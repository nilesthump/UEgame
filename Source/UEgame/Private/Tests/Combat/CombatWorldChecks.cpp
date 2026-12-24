#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Combat/CombatWorldFixture.h"
#include "Combat/ExperimentProjectile.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRelativeCheck,"UEgame.B06.World.RelativeContactAndCut",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatRelativeCheck::RunTest(const FString&)
{
    auto Blade=[](double T){
        const auto Axis=FVector::ForwardVector.RotateAngleAxis(160*T-80,FVector::UpVector);
        return FCombatSegment{Axis*10,Axis*110,2};
    };
    auto Club=[](double T){
        const double X=110.-100.*T;
        return FCombatSegment{{X,0,-50},{X,0,50},2};
    };
    const auto Hit=FCombatContactSampler::RefineFirstContact(Blade,Club,410,.01);
    if (!TestTrue(TEXT("Rotating mid-blade and moving club cross between disjoint endpoints"),
        Hit && *Hit>.4 && *Hit<.5 && FCombatContactSampler::Separation(Blade(*Hit),Club(*Hit))<=0)) return false;
    auto Miss=[](double){return FCombatSegment{{55,0,4.01},{55,0,50},2};};
    TestFalse(TEXT("A broad candidate is not a verified hit"),
        FCombatContactSampler::RefineFirstContact(Blade,Miss,310,.01).IsSet());

    using namespace experiment::material;
    FWeaponCutProgress Cut;
    Cut.Action={{81,1,1},3};
    Cut.LimitCm=5;
    const ContactPrefix Prefix{81,0,1,1,4,2,1,1.,1.1};
    CutBudgetDelta Deltas[]{{1,1,3,1,11,7,3},{1,1,3,1,11,7,2.1}};
    MaterialTransfer Transfer{{Prefix,5},1,{},Deltas,{}};
    TestFalse(TEXT("Split pieces sharing a cut cannot exceed the blade depth"),Cut.ValidateCutBudget(Transfer));
    Deltas[1].additionalDepthCm=1;
    if (!TestTrue(TEXT("Combined depth remains within the same swing"),Cut.ValidateCutBudget(Transfer))) return false;
    Cut.PublishCutBudgetNoFail(Transfer);
    TestFalse(TEXT("Duplicate material prefix is rejected"),Cut.ValidateCutBudget(Transfer));
    TestEqual(TEXT("Depth remains with lineage through the split"),Cut.UsedDepth(11,7),4.);
    const auto BehindWall=[](double Distance,bool bClub){
        FCombatWorldFixture F;
        if (!F.Open({Distance,0,0},{900,350,0})) return false;
        auto* Wall=NewObject<UBoxComponent>(F.Root);
        Wall->SetBoxExtent(FVector(3,180,180));
        Wall->SetWorldLocation(F.Origin+FVector(75,0,0));
        Wall->SetCollisionProfileName(TEXT("BlockAll"));
        Wall->RegisterComponent();
        if (bClub && !F.Driver->RequestNpcAttack(F.Keys[2],-FVector::ForwardVector,
            experiment::DodgeThreatKind::Horizontal)) return false;
        return F.Queue(EPlayerAttack::Horizontal) && F.Step(.01f) && F.Step(.4f) &&
            F.Vital[2]->IsAlive() && F.Vital[2]->CaptureState().LaunchSerial==0 &&
            F.Vital[0]->CaptureState().StaggerUntil==0 && F.Vital[0]->CaptureState().State.health==F.Data->PlayerHealth;
    };
    TestTrue(TEXT("A blocking box clips the blade before a body"),BehindWall(168,false));
    TestTrue(TEXT("A blocking box also prevents a geometric crossing from parrying through it"),BehindWall(216,true));
    return true;
}

namespace
{
bool CheckBoundaryFlights(FAutomationTestBase& Test)
{
    using Map=FCombatDataMapper;
    using Path=experiment::LatitudeTrajectory;
    TArray<FCombatIgnition> Ignitions;
    FCombatEnvironmentPort Port;
    Port.CutLimitCm=5.;
    Port.PreparePrefix=[](const FCombatEnvironmentSpan& Span){return TOptional<double>(Span.Seconds);};
    Port.CommitPrefix=[&](const FCombatEnvironmentSpan& Span){Ignitions.Append(Span.Ignitions);return true;};
    Port.AbortPrefix=[]{};
    FCombatWorldFixture F;
    if (!Test.TestTrue(TEXT("The high-latitude cap admits the full configured range"),
        F.Open({750,0,0},{900,130,0},{1200,650,0},{},MoveTemp(Port),48.))) return false;
    const auto& Frame=*F.Root->GetResolvedFrame();
    const FVector Center=Map::Centimeters(Frame.centerMeters);
    const FVector East=Map::ToVector(Frame.east);
    const FVector Up=Map::ToVector(Frame.up).RotateAngleAxis(-12.,East);
    const FVector North=FVector::CrossProduct(Up,East);
    TArray<const UBoxComponent*> Walls;
    F.Root->GetAirWalls(Walls);
    const UBoxComponent* NorthWall=nullptr;
    for (const auto* Wall:Walls)
        if (FVector::DotProduct(Wall->GetComponentLocation()-Center,Map::ToVector(Frame.north))>0.)
            NorthWall=Wall;
    if (!NorthWall) return false;

    auto Shoot=[&](EPlayerAttack Attack,FVector Heading,double Pitch,const UPrimitiveComponent* Expected)
    {
        Ignitions.Reset();
        const double Angle=FMath::DegreesToRadians(Pitch);
        const FVector Aim=Heading*FMath::Cos(Angle)+Up*FMath::Sin(Angle);
        // Locate the physical muzzle at 60 degrees, including the forward offset.
        const double Radius=Frame.radiusMeters*100.+110.;
        const double High=Radius+F.Data->MuzzleHeightCm;
        const double Side=F.Data->MuzzleForwardCm*FMath::Cos(Angle);
        const FVector BodyUp=(Up*FMath::Sqrt(High*High-Side*Side)-Heading*Side)/High;
        F.Origin=Center+Radius*BodyUp;
        if (!F.Hero->SetActorLocationAndRotation(F.Origin,FQuat::FindBetweenNormals(FVector::UpVector,BodyUp),
            false,nullptr,ETeleportType::TeleportPhysics) || !F.Queue(Attack,Aim) || !F.Step(.01f) ||
            F.Batches.Last().Executions.Num()!=1) return false;
        AExperimentProjectile* P=nullptr;
        for (TActorIterator<AExperimentProjectile> It(F.World);It;++It)
            if (It->ReadFlight().Entity==F.NextEntity && It->ReadFlight().Action.source==Map::ToCore(F.Keys[0])) P=*It;
        if (!P) return false;
        const auto Flight=P->ReadFlight();
        const auto Move=Attack==EPlayerAttack::Rock ? experiment::CombatMove::Rock : experiment::CombatMove::Fireball;
        const auto& Launch=Flight.Launch;
        const auto Start=Path::SampleAtDistance(Launch,0.);
        const auto Muzzle=Map::Centimeters(Launch.muzzleMeters);
        if (!Start || Flight.Move!=Move || Flight.bEnded || Launch.frame!=Frame || Launch.rangeMeters!=F.Data->ProjectileRangeMeters ||
            !FMath::IsNearlyEqual(FMath::RadiansToDegrees(Start->latitudeRadians),60.,.001) ||
            !Map::ToVector(Launch.direction).Equals(Aim,1.e-6) || !P->GetActorLocation().Equals(Muzzle,.01)) return false;

        // Independently sweep the scene on a fixed 2 cm grid. Combat uses adaptive
        // component sweeps, and receives no synthetic contacts from this fixture.
        const auto Shape=FCollisionShape::MakeSphere(float(F.Data->ProjectileRadiusCm));
        FCollisionQueryParams Query(NAME_None,true,F.Hero);
        FVector From=Muzzle;
        double FirstCm=0.;
        for (double Cm=2.;Cm<=Launch.rangeMeters*100.;Cm+=2.)
        {
            const auto Sample=Path::SampleAtDistance(Launch,Cm/100.);
            if (!Sample) return false;
            const auto To=Map::Centimeters(Sample->positionMeters);
            FHitResult Hit;
            if (F.World->SweepSingleByChannel(Hit,From,To,FQuat::Identity,ECC_Visibility,Shape,Query))
            {
                if (Hit.GetComponent()!=Expected || Hit.bStartPenetrating) return false;
                FirstCm=Cm-2.+2.*Hit.Time;
                break;
            }
            From=To;
        }
        if (FirstCm<50. || FirstCm>=Launch.rangeMeters*100.) return false;
        if (Pitch==0. && F.World->SweepTestByChannel(Muzzle,Muzzle+Aim*FirstCm,FQuat::Identity,
            ECC_Visibility,Shape,Query)) return false;
        int32 Ends=0;
        FProjectileRuntime Terminal;
        FVector FinalPose{};
        const auto Handle=F.World->AddOnActorDestroyedHandler(FOnActorDestroyed::FDelegate::CreateLambda(
            [&](AActor* Actor){
                if (Actor==P) { ++Ends; Terminal=P->ReadFlight(); FinalPose=P->GetActorLocation(); }
            }));
        ON_SCOPE_EXIT { F.World->RemoveOnActorDestroyedHandler(Handle); };
        const double Speed=F.Data->ProjectileSpeedCmPerSecond;
        Test.AddInfo(FString::Printf(TEXT("60 deg latitude, pitch %.1f deg, %s first contact at %.3f cm"),
            Pitch,*GetNameSafe(Expected),FirstCm));
        if (!F.Step(float((FirstCm-3.)/Speed)) || Ends || !IsValid(P) || !Ignitions.IsEmpty() ||
            !FMath::IsNearlyEqual(P->ReadFlight().Travelled*100.,FirstCm-3.,.01) ||
            !F.Step(float(6./Speed)) || Ends!=1 || !F.Step(.05f)) return false;
        const auto Contact=Path::SampleAtDistance(Launch,FirstCm/100.);
        const bool bExplodes=Attack==EPlayerAttack::Fireball && Expected==F.Root->GetSurface();
        Test.AddInfo(FString::Printf(TEXT("Projectile %llu stopped at %.3f cm, ends %d, ignitions %d"),
            Flight.Entity,Terminal.Travelled*100.,Ends,Ignitions.Num()));
        return Contact && Ends==1 && Terminal.bEnded && Terminal.Entity==Flight.Entity &&
            Terminal.Action==Flight.Action && FMath::IsNearlyEqual(Terminal.Travelled*100.,FirstCm,.2) &&
            FVector::Distance(FinalPose,Map::Centimeters(Contact->positionMeters))<=.2 &&
            (bExplodes ? Ignitions.Num()==1 && Ignitions[0].ProjectileEntity==Flight.Entity &&
                Ignitions[0].Action==Flight.Action && Ignitions[0].Center.Equals(FinalPose,.01) : Ignitions.IsEmpty());
    };
    return Test.TestTrue(TEXT("An eastbound level rock curves into the north wall while its tangent misses"),
        Shoot(EPlayerAttack::Rock,East,0.,NorthWall)) &&
        Test.TestTrue(TEXT("A westbound descending rock stops on the spherical ground"),
            Shoot(EPlayerAttack::Rock,-East,-18.,F.Root->GetSurface())) &&
        Test.TestTrue(TEXT("A steep oblique fireball reaches the nearby air wall without ignition"),
            Shoot(EPlayerAttack::Fireball,(East+North).GetSafeNormal(),80.,NorthWall)) &&
        Test.TestTrue(TEXT("A steep descending fireball terminates and ignites once on the actual cap"),
            Shoot(EPlayerAttack::Fireball,(-East-North).GetSafeNormal(),-84.,F.Root->GetSurface()));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatProjectileCheck,"UEgame.B06.World.ProjectileBatch",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatProjectileCheck::RunTest(const FString&)
{
    if (!CheckBoundaryFlights(*this)) return false;
    FCombatWorldFixture F;
    if (!TestTrue(TEXT("Bound the actual spherical collision and six NPC capsules"),
        F.Open({420,0,0},{820,105,0},{820,0,0}))) return false;
    auto* Obstacle=NewObject<UBoxComponent>(F.Root);
    Obstacle->SetBoxExtent(FVector(2,30,50));
    Obstacle->SetWorldLocation(F.Origin+FVector(42,0,20));
    Obstacle->SetCollisionProfileName(TEXT("BlockAll"));
    Obstacle->RegisterComponent();
    if (!TestTrue(TEXT("Obstructed third-person muzzle rejects creation and use"),
        F.Queue(EPlayerAttack::Rock) && F.Step(.02f) && F.Batches.Last().Executions.IsEmpty())) return false;
    Obstacle->DestroyComponent();
    if (!TestTrue(TEXT("Release commits one directed magic use before impact"),
        F.Queue(EPlayerAttack::Rock) && F.Step(.02f) && F.Batches.Last().Executions.Num()==1 &&
        F.Batches.Last().Executions[0].bDirected && F.Batches.Last().Executions[0].Kind==experiment::ActionKind::Magic &&
        F.Vital[2]->IsAlive())) return false;
    if (!TestTrue(TEXT("Coarse frame rock stops on the first body and never pierces"),
        F.Step(.5f) && !F.Vital[2]->IsAlive() && F.Vital[3]->IsAlive() && F.Vital[1]->IsAlive() &&
        F.Batches.Last().Executions.IsEmpty())) return false;
    if (!TestTrue(TEXT("A new fireball launches through the retired combat target"),
        F.Queue(EPlayerAttack::Fireball) && F.Step(.02f) && F.Batches.Last().Executions.Num()==1)) return false;
    if (!TestTrue(TEXT("Only one stable result reports both explosion victims and an unharmed caster"),
        F.Step(.5f) && !F.Vital[3]->IsAlive() && !F.Vital[1]->IsAlive() &&
        !F.Batches.Last().Encounter.childAlive && F.Batches.Last().Encounter.playerAlive &&
        F.Batches.Last().Executions.IsEmpty())) return false;
    F.Characters[4]->Destroy();
    TestFalse(TEXT("A missing required actor invalidates the encounter"),F.Driver->IsCombatReady());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatParryCheck,"UEgame.B06.World.ParryAndLanding",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatParryCheck::RunTest(const FString&)
{
    FCombatWorldFixture F;
    if (!F.Open({216,0,0},{900,350,0})) return false;
    const auto Goblin=F.Keys[2];
    auto* GoblinActor=F.Characters[2];
    auto* Motion=GoblinActor->GetCharacterMovement();
    Motion->SetMovementMode(MOVE_None);
    if (!TestFalse(TEXT("A movement component rejecting launch cannot accept a parry plan"),
        F.Vital[2]->CanReceiveLaunch())) return false;
    // Both characters must settle on the same physical surface before their
    // horizontal swing planes are sampled. The player starts in Falling.
    auto* PlayerMotion=F.Hero->GetCharacterMovement();
    for (auto* Move:{PlayerMotion,Motion})
    {
        Move->bRunPhysicsWithNoController=true;
        Move->SetMovementMode(MOVE_Falling);
        for (int32 I=0;I<60 && Move->IsFalling();++I) Move->StartNewPhysics(.016f,0);
    }
    const auto HeightGap=FMath::Abs(GoblinActor->GetActorLocation().Z-F.Hero->GetActorLocation().Z);
    const double CombinedRadius=F.Data->SwordRadiusCm+F.Data->ClubRadiusCm;
    if (!TestTrue(FString::Printf(TEXT("Both fighters reached the floor within swing height: player=%s (mode %d), goblin=%s (mode %d), gap=%.3f cm, reach=%.3f cm"),
        *F.Hero->GetActorLocation().ToString(),int32(PlayerMotion->MovementMode.GetValue()),
        *GoblinActor->GetActorLocation().ToString(),int32(Motion->MovementMode.GetValue()),HeightGap,CombinedRadius),
        PlayerMotion->IsMovingOnGround() && Motion->IsMovingOnGround() && HeightGap<CombinedRadius)) return false;
    if (!TestTrue(TEXT("A live movement binding can accept a launch"),F.Vital[2]->CanReceiveLaunch())) return false;
    if (!TestTrue(TEXT("Existing club and sword are both active on the next common span"),
        F.Driver->RequestNpcAttack(Goblin,-FVector::ForwardVector,experiment::DodgeThreatKind::Horizontal) &&
        F.Queue(EPlayerAttack::Horizontal) && F.Step(.02f) && F.Driver->FindWeapon(Goblin)->ReadWeapon().Swing &&
        F.Driver->FindWeapon(F.Keys[0])->ReadWeapon().Swing)) return false;
    const auto& Player=F.Vital[0]->CaptureState();
    const auto& Victim=F.Vital[2]->CaptureState();
    const auto* Sword=F.Driver->FindWeapon(F.Keys[0]);
    const auto* Club=F.Driver->FindWeapon(Goblin);
    const double Midpoint=(F.Data->SwordSeconds+F.Data->ClubWindupSeconds)*.5;
    const auto BladePose=Sword->SampleMotion(F.Hero->GetActorLocation(),Midpoint);
    const auto ClubPose=Club->SampleMotion(GoblinActor->GetActorLocation(),Midpoint);
    const double Gap=FCombatContactSampler::Separation(BladePose,ClubPose);
    if (!TestTrue(FString::Printf(TEXT("The committed swings cross at %.3f s: surface gap %.3f cm, blade %s to %s, club %s to %s"),
        Midpoint,Gap,*BladePose.A.ToString(),*BladePose.B.ToString(),*ClubPose.A.ToString(),*ClubPose.B.ToString()),
        Gap<=0)) return false;
    const bool bAdvanced=F.Step(.2f);
    if (!TestTrue(FString::Printf(TEXT("Verified blade crossing drops the club and staggers the player without damage: step=%d hp=%.2f/%.2f stagger=%.3f now=%.3f dropped=%d sword=%d launch=%llu consumed=%llu"),
        int32(bAdvanced),Player.State.health,Victim.State.health,Player.StaggerUntil,F.Now,
        int32(Club->ReadWeapon().bDropped),int32(Sword->ReadWeapon().Swing.IsSet()),Victim.LaunchSerial,Victim.ConsumedLaunch),
        bAdvanced && Player.State.health==F.Data->PlayerHealth && Player.StaggerUntil>F.Now &&
        Club->ReadWeapon().bDropped && !Sword->ReadWeapon().Swing &&
        Victim.LaunchSerial==1 && Victim.ConsumedLaunch==0 && Victim.State.health==F.Data->GoblinHealth)) return false;
    FWorldAudioFrame Clash;
    Clash.World={81,1,0};
    F.Driver->AppendAudioFrame(Clash);
    if (!TestTrue(TEXT("A blade crossing emits one player swing and one parry without a body hit"),
        Clash.Events.Num()==2 && Clash.Events[0].Cue==WorldAudioCueId(EWorldAudioCue::SwordSwing) &&
        Clash.Events[1].Cue==WorldAudioCueId(EWorldAudioCue::Parry) &&
        Clash.Events[1].Source.Entity==Goblin.Entity)) return false;
    if (!TestTrue(TEXT("The committed launch is consumed by CharacterMovement"),
        Motion->HandlePendingLaunch() && Motion->IsFalling() && Motion->Velocity.Z>0)) return false;
    if (!TestTrue(TEXT("An intent pending at stagger has no execution"),
        F.Queue(EPlayerAttack::Rock) && F.Step(.01f) && F.Batches.Last().Executions.IsEmpty())) return false;
    const auto Start=GoblinActor->GetActorLocation();
    double Apex=0;
    for (int32 I=0;I<180 && !Victim.ConsumedLaunch;++I)
    {
        Motion->StartNewPhysics(.016f,0);
        Apex=FMath::Max(Apex,GoblinActor->GetActorLocation().Z-Start.Z);
        if (!F.Step(.016f)) return false;
    }
    if (!TestTrue(FString::Printf(TEXT("A real flight, floor sweep and first pre-impact speed produce one survivable landing: apex=%.2f deltaX=%.2f mode=%d consumed=%llu hp=%.2f resting=%d"),
        Apex,GoblinActor->GetActorLocation().X-Start.X,int32(Motion->MovementMode.GetValue()),
        Victim.ConsumedLaunch,Victim.State.health,int32(Club->ReadWeapon().bResting)),
        Apex>150 && GoblinActor->GetActorLocation().X>Start.X+100 && Motion->IsMovingOnGround() &&
        Victim.ConsumedLaunch==1 && Victim.State.health<F.Data->GoblinHealth && Victim.State.health>0 &&
        F.Driver->FindWeapon(Goblin)->ReadWeapon().bResting)) return false;
    FWorldAudioFrame Landing;
    Landing.World={81,1,0};
    F.Driver->AppendAudioFrame(Landing);
    if (!TestTrue(TEXT("A failed cast and a damaging fall produce only a single hit sound"),
        Landing.Events.Num()==1 && Landing.Events[0].Cue==WorldAudioCueId(EWorldAudioCue::Hit) &&
        Landing.Events[0].Source.Entity==Goblin.Entity)) return false;
    FHitResult Floor;
    Floor.bBlockingHit=true;
    const auto Health=Victim.State.health;
    GoblinActor->Landed(Floor);
    if (!TestTrue(TEXT("Further callbacks cannot reapply that launch"),F.Step(.03f) && Victim.State.health==Health)) return false;
    return F.CheckConsumedLanding(*this);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatEncounterCheck,"UEgame.B06.World.EncounterTiming",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatEncounterCheck::RunTest(const FString&)
{
    FCombatWorldFixture F;
    FCombatTarget Target{};
    TArray<bool> Decisions;
    int32 Directed=0;
    FCombatEncounterPort Port;
    Port.Current=[&]{return Target;};
    Port.OnDirected=[&](const FCombatExecution&){
        ++Directed;
        if (Target.Key!=F.Keys[0]) Target={F.Keys[0],Target.Revision+1};
    };
    Port.CanStart=[](FSphericalMotionKey,FCombatTarget,FVector,experiment::DodgeThreatKind){return true;};
    Port.Resolved=[&](FSphericalMotionKey,FCombatTarget,experiment::DodgeThreatKind,bool bAccepted){
        Decisions.Add(bAccepted);
    };
    // Keep the weapons outside one another's reach while isolating target
    // revision from the independently tested parry interruption.
    if (!F.Open({320,0,0},{470,0,0},{1000,320,0},MoveTemp(Port))) return false;
    F.Characters[2]->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Target={F.Keys[1],1};
    const auto Request=[&](){
        return F.Driver->RequestNpcAttack(F.Keys[2],-FVector::ForwardVector,experiment::DodgeThreatKind::Vertical);
    };
    const auto Phase=[&](){return F.Driver->FindWeapon(F.Keys[2])->Phase();};
    if (!Request()) return false;
    ++Target.Revision;
    if (!TestTrue(TEXT("A queued request must still refer to the current logical target"),
        F.Step(.01f) && Decisions.Num()==1 && !Decisions[0] && Phase()==ECombatAttackPhase::Idle)) return false;
    if (!TestTrue(TEXT("A directed player use cancels the old windup at that ordered point"),
        Request() && F.Queue(EPlayerAttack::Vertical) && F.Step(.01f) && Decisions.Num()==2 && Decisions[1] &&
        Directed==1 && Phase()==ECombatAttackPhase::Idle)) return false;
    if (!TestTrue(TEXT("Repeated direction without an actual switch preserves the committed threat"),
        Request() && F.Queue(EPlayerAttack::Vertical) && F.Step(.01f) && Decisions.Num()==3 && Decisions[2] &&
        Directed==2 && Phase()==ECombatAttackPhase::Windup &&
        !F.Driver->CaptureThreats(F.Keys[0]).ActiveSweeps.IsEmpty())) return false;
    if (!F.Step(.04f) || Phase()!=ECombatAttackPhase::Active) return false;
    Target={F.Keys[1],Target.Revision+1};
    return TestTrue(TEXT("An active swing survives a switch, then leaves the threat list during recovery"),
        F.Step(.02f) && Phase()==ECombatAttackPhase::Active && F.Step(.32f) &&
        Phase()==ECombatAttackPhase::Recovery && F.Driver->CaptureThreats(F.Keys[0]).ActiveSweeps.IsEmpty());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatPrefixCheck,"UEgame.B06.World.CommonPrefix",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatPrefixCheck::RunTest(const FString&)
{
    bool bShortened=false,bCommittedShort=false;
    int32 Aborted=0,Ignitions=0;
    FCombatEnvironmentPort Port;
    Port.CutLimitCm=5;
    Port.QueryWood=[](const FCombatWoodQuery& Q,TArray<FCombatWoodHit>& Hits){
        if (Q.Bodies.Num()!=7 || Q.Bodies[0].Key.Entity!=1 || Q.Bodies[0].Begin.Radius<=0) return false;
        if (Q.StartMeters<2 && Q.EndMeters>=2)
            Hits.Add({{600,1,1,1},2,2.});
        return true;
    };
    Port.PreparePrefix=[&](const FCombatEnvironmentSpan& Span)->TOptional<double>{
        if (!bShortened && !Span.Ignitions.IsEmpty())
        {
            bShortened=true;
            return Span.Seconds*.5;
        }
        return Span.Seconds;
    };
    Port.AbortPrefix=[&]{++Aborted;};
    Port.CommitPrefix=[&](const FCombatEnvironmentSpan& Span){
        if (bShortened && !bCommittedShort)
        {
            if (!Span.Ignitions.IsEmpty()) return false;
            bCommittedShort=true;
        }
        if (!Span.Ignitions.IsEmpty())
        {
            if (!bCommittedShort || Span.Ignitions.Num()!=1 || Span.Ignitions[0].ProjectileEntity!=101 ||
                Span.Ignitions[0].Action.serial!=1 || Span.Ignitions[0].RadiusCm<=0) return false;
            ++Ignitions;
        }
        return true;
    };
    FCombatWorldFixture F;
    if (!F.Open({750,0,0},{900,130,0},{1200,650,0},{},MoveTemp(Port))) return false;
    return TestTrue(TEXT("Shorter preparation discards its longer fire coverage; wood receives one final ignition"),
        F.Queue(EPlayerAttack::Fireball) && F.Step(.01f) && F.Step(.5f) && F.Step(.1f) &&
        Aborted==1 && bShortened && bCommittedShort && Ignitions==1 && F.Vital[2]->IsAlive() &&
        F.Batches[0].Executions.Num()==1 && F.Batches.Last().Executions.IsEmpty());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatObstructionCheck,"UEgame.B06.World.BladeObstruction",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatObstructionCheck::RunTest(const FString&)
{
    FCombatWorldFixture F;
    int32 Rejected=0,Aborted=0;
    double Elapsed=0.;
    FCombatEnvironmentPort Port;
    Port.CutLimitCm=5.;
    Port.PreparePrefix=[&](const FCombatEnvironmentSpan& Span)->TOptional<double>{
        if (Span.Bodies.Num()!=7 || Span.Bodies[0].Key!=F.Keys[0] || Span.Bodies[0].End.Radius<=0.) return {};
        if (Span.Bodies[1].Support.IsValid() || Span.Bodies[3].Support.Get()!=F.Root->GetSurface())
        {
            AddError(FString::Printf(TEXT("Unexpected support in air %s or on floor %s"),
                *GetNameSafe(Span.Bodies[1].Support.Get()),*GetNameSafe(Span.Bodies[3].Support.Get())));
            return {};
        }
        if (!Span.Cut) return Span.Seconds;
        if (!Span.bVertical || !Span.LockedForward.Equals(FVector::ForwardVector,.001) ||
            Span.Cut->LimitCm!=5. || !Span.Cut->Entries.empty()) return {};
        ++Rejected;
        return 0.;
    };
    Port.AbortPrefix=[&]{++Aborted;};
    Port.CommitPrefix=[&](const FCombatEnvironmentSpan& Span){
        if (Span.Cut || Span.bVertical || !Span.LockedForward.IsZero()) return false;
        Elapsed+=Span.Seconds;
        return true;
    };
    if (!F.Open({750,0,0},{900,130,0},{1200,650,0},{},MoveTemp(Port))) return false;
    // The capsule is above standing distance. Even a previously walkable
    // cached surface is not evidence that the body still rests on it.
    auto* Movement=F.Characters[1]->GetCharacterMovement();
    Movement->SetMovementMode(MOVE_Walking);
    F.Characters[1]->AddActorWorldOffset(FVector::UpVector*100.,false,nullptr,ETeleportType::TeleportPhysics);
    Movement->CurrentFloor.bBlockingHit=true;
    Movement->CurrentFloor.bWalkableFloor=true;
    Movement->CurrentFloor.bLineTrace=false;
    Movement->CurrentFloor.FloorDist=1.f;
    Movement->CurrentFloor.HitResult.Component=F.Characters[2]->GetCapsuleComponent();
    auto* Standing=F.Characters[3];
    auto* Landing=Standing->GetCharacterMovement();
    Landing->bRunPhysicsWithNoController=true;
    Landing->SetMovementMode(MOVE_Falling);
    for (int32 I=0;I<60 && Landing->IsFalling();++I) Landing->StartNewPhysics(.016f,0);
    FFindFloorResult Actual;
    Standing->GetCharacterMovement()->FindFloor(Standing->GetActorLocation(),Actual,false);
    if (!TestTrue(FString::Printf(TEXT("Standing capsule has a physical floor, distance %.3f mode %d blocker %s"),
        Actual.GetDistanceToFloor(),int32(Landing->MovementMode.GetValue()),
        *GetNameSafe(Actual.HitResult.GetComponent())),Actual.IsWalkableFloor() &&
        Actual.GetDistanceToFloor()<=UCharacterMovementComponent::MAX_FLOOR_DIST)) return false;
    if (!TestTrue(TEXT("A vertical execution starts once before meeting the obstruction"),
        F.Queue(EPlayerAttack::Vertical) && F.Step(.01f) && F.Batches[0].Executions.Num()==1 &&
        F.Driver->FindWeapon(F.Keys[0])->ReadWeapon().Swing.IsSet())) return false;
    return TestTrue(TEXT("Blocking at zero distance aborts only the blade and commits elapsed time once"),
        F.Step(.04f) && F.Step(.01f) && Rejected==1 && Aborted==1 && FMath::IsNearlyEqual(Elapsed,.06,1.e-6) &&
        !F.Driver->FindWeapon(F.Keys[0])->ReadWeapon().Swing && F.Batches.Last().Executions.IsEmpty());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatStoryCheck,"UEgame.B06.World.StoryContact",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatStoryCheck::RunTest(const FString&)
{
    FCombatWorldFixture F;
    if (!F.Open({173,0,0},{950,350,0},{205,115,0})) return false;
    auto* Story=F.World->SpawnActor<AActor>();
    if (!Story) return false;
    ON_SCOPE_EXIT { Story->Destroy(); };
    Story->SetCanBeDamaged(false);
    auto* Box=NewObject<UBoxComponent>(Story);
    Story->SetRootComponent(Box);
    Box->SetBoxExtent({28,33,90});
    Box->SetCollisionObjectType(ECC_Pawn);
    Box->SetCollisionResponseToAllChannels(ECR_Block);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Box->SetWorldLocation(F.Origin+FVector(125,0,0));
    Box->RegisterComponent();
    const FSphericalMotionKey Key{81,500,1,F.Root->GetSpatialRevision(),0};
    if (!TestTrue(TEXT("A registered story box has no character health or motion requirement"),
        F.Driver->RegisterStoryParticipant(Key,*Box) && !F.Driver->RegisterStoryParticipant(Key,*Box))) return false;
    if (!TestTrue(TEXT("The first box stops a physical projectile without injuring the target behind it"),
        F.Queue(EPlayerAttack::Rock) && F.Step(.01f) && F.Batches.Last().Executions.Num()==1 &&
        F.Step(.25f) && F.Vital[2]->IsAlive() && F.Vital[3]->IsAlive())) return false;
    if (!TestTrue(TEXT("The same box cannot truncate the blade before its next real target"),
        F.Queue(EPlayerAttack::Horizontal) && F.Step(.01f) && F.Step(.36f) &&
        !F.Vital[2]->IsAlive() && F.Vital[3]->IsAlive())) return false;
    if (!TestTrue(TEXT("A fireball explodes at the box and reaches the second nearby target"),
        F.Queue(EPlayerAttack::Fireball) && F.Step(.01f) && F.Step(.25f) && !F.Vital[3]->IsAlive() &&
        IsValid(Story) && !Story->CanBeDamaged() && !Story->FindComponentByClass<UExperimentCombatantComponent>()))
        return false;
    Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    return TestFalse(TEXT("A retired story proxy cannot attest readiness"),F.Driver->IsCombatReady());
}
#endif
