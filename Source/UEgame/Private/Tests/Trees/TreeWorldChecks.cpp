#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/Trees/TreeWorldFixture.h"
#include "Tests/Trees/TreePassageChecks.h"
#include "Combat/CombatSpan.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "World/Trees/TreeCheckpointParticipant.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeGeometryCheck,"UEgame.B08.World.Geometry",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FTreeGeometryCheck::RunTest(const FString&)
{
    FTreeWorldFixture F;
    double Reach{};
    if (!TestTrue(TEXT("Installed the initial Chaos convex"),F.Open() && F.Ray(100,Reach) && FMath::Abs(Reach+28)<.1))
        return false;
    auto* Tree=F.Find();
    const auto Prior=Tree->CaptureMaterial().Key;
    F.Blade(-36,15);
    const auto Short=F.Prepare();
    if (!TestTrue(TEXT("A long stroke yields the approach and 16 cm of fresh material"),
        Short && FMath::IsNearlyEqual(*Short/F.Input.Seconds,24./51.,1.e-7) &&
        F.Weapon.Entries.empty() && F.Revision==1 && Tree->CaptureMaterial().Key==Prior)) return false;
    F.Blade(-36,-12);
    if (!TestTrue(TEXT("A prepared replacement stays hidden from scene traces"),
        F.Prepare().IsSet() && F.Prepared && F.Ray(100,Reach) && FMath::Abs(Reach+28)<.1)) return false;
    TestTrue(TEXT("Neither a shortened prefix nor speculative geometry emits sound"),
        F.ReadAudio().Events.IsEmpty());
    if (!TestTrue(TEXT("A trace enters the cut but still hits the uncut bark just above it"),
        F.Commit() && F.Ray(100,Reach) && FMath::Abs(Reach+12)<.1 && F.Ray(108,Reach) &&
        FMath::Abs(Reach+28)<.1 && F.Weapon.Entries.size()==1 && F.PreparedRegions>=3 &&
        FMath::IsNearlyEqual(F.Weapon.Entries[0].UsedCm,16.,.001))) return false;
    TestTrue(TEXT("Another run, driver epoch or recovery cannot drain the committed contact"),
        F.ReadAudio({18,1,0}).Events.IsEmpty() && F.ReadAudio({17,2,0}).Events.IsEmpty() &&
        F.ReadAudio({17,1,1}).Events.IsEmpty());
    const auto Contact=F.ReadAudio();
    TestTrue(TEXT("The cut has an independent local position and a stable world anchor"),
        Contact.Sources.Num()==1 && Contact.Sources[0].Domain==EWorldAudioDomain::Trees &&
        Contact.Events.Num()==1 && Contact.Events[0].Cue==WorldAudioCueId(EWorldAudioCue::WoodCut) &&
        Contact.Events[0].Source.Anchor.Get()==F.Host->GetRootComponent() &&
        Contact.Events[0].Position.Equals(F.Origin+FVector(0,0,100),.01) && F.ReadAudio().Events.IsEmpty());
    FSphericalObstacleUpdate Snapshot;
    const auto Key=Tree->CaptureMaterial().Key;
    const experiment::SphericalFrame Frame{FTreeDataMapper::Value(F.Center*.01),5000.,
        {1,0,0},{0,1,0},{0,0,1},{0,1,0},{0,0,1}};
    const auto Muzzle=FTreeDataMapper::Value((F.Origin+FVector(-60,0,100))*.01);
    FCombatWoodQuery Query{17,0,1,1,F.Weapon.Action,{Frame,Muzzle,{1,0,0},1.},.05,0.,1.,1.,.02,{}};
    TArray<FCombatWoodHit> Hits;
    if (!TestTrue(TEXT("A small projectile enters the real opening before meeting the installed rear wall"),
        F.Trees->QueryWood(Query,Hits) && !Hits.IsEmpty() && Hits[0].Geometry==Key &&
        FMath::IsNearlyEqual(Hits[0].DistanceMeters,.47,.002))) return false;
    Query.Recovery=1;
    TestFalse(TEXT("A stale projectile cannot reference the new wood"),F.Trees->QueryWood(Query,Hits));
    TestTrue(TEXT("Only the new frozen collision geometry resolves for navigation"),
        !F.Trees->ResolveObstacle(Prior,Snapshot) && F.Trees->ResolveObstacle(Key,Snapshot) &&
        Snapshot.Source==Tree->Geometry() && Snapshot.WorldVertices.Num()>12 && Snapshot.Indices.Num()>24);
    F.Blade(-12,5);
    const auto Exhausted=F.Prepare();
    TestTrue(TEXT("A second sample of this swing cannot spend again"),Exhausted && *Exhausted==0 && !F.Prepared);
    F.Input.Cut=nullptr;
    TestTrue(TEXT("Burn thins the actual query hull and retains the previous opening"),
        F.Advance(.8) && !F.BeforeCuts.IsEmpty() && F.Ray(108,Reach) && FMath::Abs(Reach+22.4)<.1 &&
        Tree->CaptureMaterial().Wood.kind==experiment::TimberKind::Standing &&
        Tree->CaptureMaterial().Wood.cuts.size()==1);
    TestTrue(TEXT("Burn and exhausted cut budget produce no new blade events"),F.ReadAudio().Events.IsEmpty());
    F.Trees->ClearForest();
    FTreeWorldFixture Arc;
    if (!Arc.Open()) return false;
    Arc.Input.Cut=&Arc.Weapon;
    const auto Grip=Arc.Origin+FVector(-90,0,100);
    const auto Sword=[&](double Seconds){
        const auto Axis=FVector::ForwardVector.RotateAngleAxis(450.*Seconds-72.,FVector::UpVector);
        return FCombatSegment{Grip,Grip+Axis*125.,4};
    };
    uint64 Opening{};
    for (int32 Action=1;Action<=3;++Action)
    {
        Arc.Weapon.Action.serial=Action;
        Arc.Weapon.Entries.clear();
        for (double Start=0;Start<.32;)
        {
            Arc.Input.SwordStart=Sword(Start);
            Arc.Input.Seconds=FMath::Min(.008,.32-Start);
            for (;;)
            {
                Arc.Input.SwordEnd=Sword(Start+Arc.Input.Seconds);
                const auto Prefix=Arc.Prepare();
                if (!TestTrue(TEXT("A rotating sword returned a valid common prefix"),Prefix.IsSet())) return false;
                if (*Prefix==Arc.Input.Seconds || *Prefix==0.)
                {
                    Arc.Input.Seconds=*Prefix;
                    break;
                }
                Arc.Input.Seconds=*Prefix;
            }
            if (!Arc.Input.Seconds) break;
            if (!TestTrue(TEXT("Installed the partial arc"),Arc.Commit())) return false;
            Start+=Arc.Input.Seconds;
            if (Arc.Find(1001)) break;
        }
        if (!TestTrue(FString::Printf(TEXT("Arc %d spent only its own depth at the same opening"),Action),
            Arc.Weapon.Entries.size()==1 && (!Opening || Opening==Arc.Weapon.Entries[0].CutId) &&
            Arc.Weapon.Entries[0].UsedCm>0 && Arc.Weapon.Entries[0].UsedCm<=16)) return false;
        Opening=Arc.Weapon.Entries[0].CutId;
        const auto Audio=Arc.ReadAudio();
        TestTrue(TEXT("All committed substeps of one curved stroke share one cut sound"),
            Audio.Events.Num()==(Action==3 ? 2 : 1) &&
            Audio.Events[0].Cue==WorldAudioCueId(EWorldAudioCue::WoodCut) &&
            (Action!=3 || Audio.Events[1].Cue==WorldAudioCueId(EWorldAudioCue::TreeBreak)));
    }
    TestTrue(TEXT("Three rotating blade contacts break the same live timber"),Arc.Find(1001)!=nullptr);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeBarrierCheck,"UEgame.B08.World.CommonBarrier",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FTreeBarrierCheck::RunTest(const FString&)
{
    FTreeWorldFixture F;
    if (!TestTrue(TEXT("Two independently installed trees"),F.Open(true))) return false;
    auto* First=F.Find()->Geometry();
    auto* Second=F.Find(1001)->Geometry();
    F.Blade(-36,-12);
    auto Intact=[&](){
        return F.Find()->Geometry()==First && F.Find(1001)->Geometry()==Second && F.Weapon.Entries.empty() &&
            F.Revision==1 && First->ValidateStagedBody(true) && Second->ValidateStagedBody(true);
    };
    F.Input.Bodies.Add({{17,25,1,1,0},{{},{},30},{{},{},30},Second});
    auto Short=F.Prepare();
    TestTrue(TEXT("A supported second tree clips the entire rigid sword"),Short &&
        FMath::IsNearlyEqual(*Short/F.Input.Seconds,1./3.,1.e-7) && !F.Prepared && Intact());
    F.Input.Bodies.Reset();
    F.Input.Cut=nullptr;
    TestTrue(TEXT("Removing support cannot replay a refused attack"),F.Find()->CaptureMaterial().Wood.cuts.empty());
    F.Blade(-36,-12);
    F.bReject=true;
    TestTrue(TEXT("Environment refusal keeps both old hulls and ledger"),!F.Advance() && F.Aborted==1 && Intact());
    F.bReject=false;
    F.Trees->FailNextActivationForTest();
    TestTrue(TEXT("Failure after the first activation restores the entire collision group"),
        !F.Advance() && F.Aborted==2 && Intact());
    if (!TestTrue(TEXT("Prepared for an arbitration change"),F.Prepare().IsSet() && F.Prepared)) return false;
    ++F.Weapon.Revision;
    TestTrue(TEXT("Stale swing cursor cannot publish"),!F.Commit() && F.Aborted==3 && Intact());
    TestTrue(TEXT("Rejected patch, failed activation and stale cursor leave no pending sounds"),
        F.ReadAudio().Events.IsEmpty());
    TestTrue(TEXT("A fresh prefix publishes all participants once"),
        F.Advance() && F.Revision==2 && F.Weapon.Entries.size()==2 &&
        F.Find()->Geometry()!=First && F.Find(1001)->Geometry()!=Second && !F.Commit() && F.Revision==2);
    const auto Pair=F.ReadAudio();
    TestTrue(TEXT("Two independent trunks in one swing keep their own strike locations"),
        Pair.Events.Num()==2 && Pair.Events[0].Serial<Pair.Events[1].Serial &&
        FMath::IsNearlyEqual(FVector::Dist(Pair.Events[0].Position,Pair.Events[1].Position),95.,.01));
    F.Trees->FailNextNavigationForTest();
    ++F.Weapon.Action.serial;
    F.Weapon.Entries.clear();
    F.Blade(-36,4);
    TestTrue(TEXT("Failed notification closes the next interval without undoing a committed one"),
        F.Advance() && F.Revision==3 && !F.Trees->IsForestReady() && !F.Prepare() && F.Weapon.Entries.size()==2);
    return true;
}

namespace
{
bool CheckRiderSupport(FAutomationTestBase& Test)
{
    FTreeWorldFixture F;
    if (!Test.TestTrue(TEXT("The severed log is ready for its first falling interval"),
        F.Open() && F.Fell() && F.Find(1001)->Motion()->CaptureMotion().Mode==ETreeMotion::Fall)) return false;
    auto* Log=F.Find(1001);
    const auto Begin=Log->GetActorTransform();
    const auto Key=Log->CaptureMaterial().Key;
    const auto Start=F.Origin+FVector(0,0,F.Config->HeightCm+160.);
    auto* Rider=F.World->SpawnActor<ACharacter>(Start,FRotator::ZeroRotator);
    if (!Test.TestTrue(TEXT("Spawn a rider above the cut log"),IsValid(Rider))) return false;
    ON_SCOPE_EXIT { Rider->Destroy(); };
    auto* Life=NewObject<UExperimentCombatantComponent>(Rider);
    Life->RegisterComponent();
    FCombatMember Member;
    Member.Key={17,25,1,1,0};
    Member.Character=Rider;
    Member.Vital=Life;
    if (!Test.TestTrue(TEXT("Register the rider for combat support sampling"),
        Life->ResetForRun(Member.Key,experiment::CombatRole::Player,*GetDefault<UExperimentCombatConfig>()))) return false;
    constexpr float Dt=.016f;
    auto* Movement=Rider->GetCharacterMovement();
    Movement->bRunPhysicsWithNoController=true;
    Movement->SetMovementMode(MOVE_Falling);
    for (int32 I=0;I<60 && Movement->IsFalling();++I) Movement->StartNewPhysics(Dt,0);
    FFindFloorResult Floor;
    Movement->FindFloor(Rider->GetActorLocation(),Floor,false);
    if (!Test.TestTrue(FString::Printf(TEXT("Rider landed on log, floor %s, base %s, gap %.3f"),
        *GetNameSafe(Floor.HitResult.GetComponent()),*GetNameSafe(Rider->GetMovementBase()),Floor.GetDistanceToFloor()),
        Movement->IsMovingOnGround() && Rider->GetActorLocation().Z<Start.Z-40. && Floor.IsWalkableFloor() &&
        Floor.GetDistanceToFloor()<=UCharacterMovementComponent::MAX_FLOOR_DIST &&
        Floor.HitResult.GetComponent()==Log->Geometry() && Rider->GetMovementBase()==Log->Geometry())) return false;

    // Sample the installed floor through the same combat path used by the tree driver.
    F.Input.Seconds=Dt;
    const FCombatSpan Span{0.,1.,Dt};
    Member.Current=FCombatSegment::Body(*Rider->GetCapsuleComponent());
    const auto Sample=[&](){
        Member.Previous=Member.Current;
        Movement->StartNewPhysics(Dt,0);
        Member.Current=FCombatSegment::Body(*Rider->GetCapsuleComponent());
        return Span.SampleBodies(MakeArrayView(&Member,1),F.Input.Bodies) && F.Input.Bodies.Num()==1;
    };
    const auto Standing=Rider->GetActorTransform();
    if (!Test.TestTrue(TEXT("The live support prevents rotation without carrying the rider"),
        Sample() && F.Input.Bodies[0].Support.Get()==Log->Geometry() && F.Advance() &&
        Log->Motion()->CaptureMotion().Block==ETreeBlock::Supporting && Log->CaptureMaterial().Key==Key &&
        Log->GetActorTransform().Equals(Begin) && Rider->GetActorTransform().Equals(Standing,.01))) return false;

    Rider->LaunchCharacter(FVector(0,650,420),true,true);
    if (!Test.TestTrue(TEXT("The rider jumps sideways off the log"),Movement->HandlePendingLaunch())) return false;
    for (int32 I=0;I<20;++I)
    {
        const bool bRetry=(I+1)*F.Input.Seconds>F.Config->RecheckSeconds;
        if (!Test.TestTrue(TEXT("Airborne samples release the support while the rider remains tracked"),
            Sample() && Movement->IsFalling() && !Rider->GetMovementBase() &&
            !F.Input.Bodies[0].Support.IsValid() && F.Advance())) return false;
        if (bRetry)
            return Test.TestTrue(TEXT("Rotation resumes once on the first recheck after the rider clears the log"),
                Rider->GetActorLocation().Y-Standing.GetLocation().Y>F.Config->RadiusCm+
                    Rider->GetCapsuleComponent()->GetScaledCapsuleRadius() &&
                Log->Motion()->CaptureMotion().Block==ETreeBlock::None && !Log->GetActorTransform().Equals(Begin) &&
                Log->CaptureMaterial().Key.poseRevision==Key.poseRevision+1);
        if (!Test.TestTrue(TEXT("The recheck delay keeps the released wood still"),
            Log->GetActorTransform().Equals(Begin) && Log->CaptureMaterial().Key==Key)) return false;
    }
    Test.AddError(TEXT("The released log never rechecked its support"));
    return false;
}

bool FellOnSphere(FTreeWorldFixture& F,double SphereCm,double LeanDegrees,double RootDropCm=0.)
{
    if (!F.Open()) return false;
    // Move the root and radial up relative to the fixture's fixed blade.
    const auto Root=F.Origin-FVector(0,0,RootDropCm);
    F.Center=Root-FVector::UpVector.RotateAngleAxis(-LeanDegrees,FVector::RightVector)*SphereCm;
    F.Next=1000;
    const TArray<FTransform> Poses{FTransform(Root)};
    if (!F.Trees->ResetForest(17,0,F.Center,SphereCm,*F.Config,Poses,[&F](){return F.Next++;},nullptr) ||
        !F.Trees->BindDriver(1,1) || !F.Fell()) return false;
    auto* Floor=NewObject<UBoxComponent>(F.Host);
    Floor->SetBoxExtent(FVector(200,100,10));
    Floor->SetWorldLocation(Root+FVector(240,0,-10));
    Floor->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->RegisterComponent();
    return true;
}

bool CheckHighCutSweep(FAutomationTestBase& Test)
{
    FTreeWorldFixture F;
    constexpr double SphereCm=18000.;
    if (!Test.TestTrue(TEXT("Cut a 40 cm top with its actor origin 400 cm below the cap"),
        FellOnSphere(F,SphereCm,0.,300.) && FMath::IsNearlyEqual(F.Find(1001)->CaptureMaterial().Wood.base,4.,1.e-6)))
        return false;
    // The real back face only moves away from this wall. A coarse sweep
    // of the actor origin can move the top backwards across the 0.15 cm gap.
    auto* Wall=NewObject<UBoxComponent>(F.Host);
    Wall->SetBoxExtent(FVector(10,12,16));
    Wall->SetWorldLocation(F.Find()->GetActorLocation()+FVector(-38.15,0,430));
    Wall->SetCollisionProfileName(TEXT("BlockAll"));
    Wall->RegisterComponent();
    const auto* Log=F.Find(1001);
    FTreeMotionSample Turn;
    if (!Test.TestTrue(TEXT("The short top clears the rear wall during its first 4.5 degrees"),
        Log->Motion()->PlanMotionSegment(F.Input.Seconds,*F.Config,F.Center,SphereCm,F.Input.Bodies,Turn) &&
        !Turn.bBlocked && Turn.TravelCm>0.)) return false;
    const double Tolerance=F.Config->CollisionToleranceCm;
    const double Count=FMath::CeilToDouble(Turn.TravelCm/(2.*Tolerance));
    double Worst=0.;
    for (int32 I=0;I<int32(Count);++I)
    {
        const auto A=Turn.Sample(I/Count);
        const auto B=Turn.Sample((I+1)/Count);
        const auto Mid=Turn.Sample((I+.5)/Count);
        for (const double U:{0.,.25,.5,.75,1.})
        {
            const auto Exact=Turn.Sample((I+U)/Count);
            const FTransform Sweep(Mid.GetRotation(),FMath::Lerp(A.GetLocation(),B.GetLocation(),U));
            for (const auto& Hull:Log->Geometry()->CollisionSnapshot().Hulls)
                for (const auto& V:Hull.LocalCm)
                    Worst=FMath::Max(Worst,FVector::Dist(Exact.TransformPosition(V),Sweep.TransformPosition(V)));
        }
    }
    return Test.TestTrue(TEXT("The fixed orientation and origin chord together stay within tolerance"),
        Worst>0. && Worst<=Tolerance+1.e-7);
}

bool CheckTiltedHinge(FAutomationTestBase& Test,double LeanDegrees)
{
    FTreeWorldFixture F;
    constexpr double SphereCm=18000.;
    if (!Test.TestTrue(TEXT("Fell a trunk with an accepted nonradial axis"),
        FellOnSphere(F,SphereCm,LeanDegrees))) return false;
    auto* Log=F.Find(1001);
    FTreeMotionSample First;
    if (!Test.TestTrue(TEXT("Plan the tilted hinge"),
        Log->Motion()->PlanMotionSegment(F.Input.Seconds,*F.Config,F.Center,SphereCm,F.Input.Bodies,First) &&
        !First.bBlocked && First.PivotLocal.X>0.)) return false;
    const auto Hinge=First.Begin.TransformPosition(First.PivotLocal);
    // A forward lean of 0.8 degrees aligns with the locked direction at
    // 89.2 degrees and passes it at 89.5. Neither step may change the hinge.
    for (const double Angle:{89.2,.3,.5})
    {
        F.Input.Seconds=Angle/F.Config->FallDegreesPerSecond;
        if (!Test.TestTrue(TEXT("Keep the fixed pivot through and beyond alignment"),
            F.Advance() && Log->Motion()->CaptureMotion().Block==ETreeBlock::None &&
            Log->GetActorTransform().TransformPosition(First.PivotLocal).Equals(Hinge,.001))) return false;
    }
    if (!Test.TestTrue(TEXT("The tilted fall completes without reversing"),
        Log->Motion()->CaptureMotion().Mode==ETreeMotion::Drop &&
        Log->GetActorTransform().GetUnitAxis(EAxis::Z).Equals(FVector::ForwardVector,.00001))) return false;
    F.Input.Seconds=.05;
    for (int32 I=0;I<24 && Log->Motion()->CaptureMotion().Mode!=ETreeMotion::Settled;++I)
        if (!Test.TestTrue(TEXT("A tilted root still clears the stump on radial descent"),
            F.Advance() && Log->Motion()->CaptureMotion().Block==ETreeBlock::None)) return false;
    return Test.TestTrue(TEXT("The tilted log lands on the floor"),
        Log->Motion()->CaptureMotion().Mode==ETreeMotion::Settled);
}

bool CheckRadialLanding(FAutomationTestBase& Test)
{
    using namespace experiment::checkpoint;
    FTreeWorldFixture F;
    constexpr double SphereCm=18000.;
    if (!Test.TestTrue(TEXT("Fell the full trunk on the small sphere"),FellOnSphere(F,SphereCm,0.))) return false;
    auto* Log=F.Find(1001);
    const double BaseCm=Log->CaptureMaterial().Wood.base*100.;
    FTreeMotionSample First;
    if (!Test.TestTrue(TEXT("Plan a sweep from the installed cut hulls"),
        Log->Motion()->PlanMotionSegment(F.Input.Seconds,*F.Config,F.Center,SphereCm,F.Input.Bodies,First) &&
        !First.bBlocked && First.TravelCm>0)) return false;
    const auto Hinge=First.Begin.TransformPosition(First.PivotLocal);
    double Reach=0.;
    for (const auto& Hull:Log->Geometry()->CollisionSnapshot().Hulls)
        for (const auto& V:Hull.LocalCm)
            Reach=FMath::Max(Reach,FVector2D(V.X-First.PivotLocal.X,V.Z-BaseCm).Size());
    const double Arc=Reach*FMath::DegreesToRadians(F.Config->FallDegreesPerSecond)*F.Input.Seconds;
    Test.TestTrue(TEXT("Travel covers every vertex around the actual hinge"),Reach>0. && First.TravelCm+1.e-7>=Arc);

    FTreeMotionSample Tick;
    if (!Test.TestTrue(TEXT("Plan a small turn at 60 Hz"),
        Log->Motion()->PlanMotionSegment(1./60.,*F.Config,F.Center,SphereCm,F.Input.Bodies,Tick) &&
        !Tick.bBlocked && Tick.TravelCm>0.)) return false;
    constexpr double Width=.25;
    const auto A=Tick.Sample(.5-Width*.5);
    const auto B=Tick.Sample(.5+Width*.5);
    auto CoversMiddle=[&](TConstArrayView<FTreeRegionSample> Regions){
        double Furthest=0.;
        for (const auto& Region:Regions)
            for (const auto& V:Region.LocalCm)
                Furthest=FMath::Max3(Furthest,FVector::Dist(A.TransformPosition(V),B.TransformPosition(V)),
                    FVector::Dist(A.TransformVectorNoScale(V),B.TransformVectorNoScale(V)));
        return Furthest>0. && Furthest<=Tick.TravelCm*Width+1.e-7;
    };
    Test.TestTrue(TEXT("The middle quarter bounds every source vertex at 60 Hz"),CoversMiddle(Tick.Regions));
    Test.TestTrue(TEXT("The middle quarter bounds every cooked vertex at 60 Hz"),
        CoversMiddle(Log->Geometry()->CollisionSnapshot().Hulls));

    for (int32 I=0;I<10;++I)
        if (!Test.TestTrue(TEXT("Advance toward the middle of the fall"),F.Advance())) return false;
    const auto& Mid=Log->Motion()->CaptureMotion();
    if (!Test.TestTrue(TEXT("At 45 degrees the original hinge is stationary"),
        Mid.Mode==ETreeMotion::Fall && FMath::IsNearlyEqual(Mid.Remaining,UE_DOUBLE_PI/4.,1.e-7) &&
        Log->GetActorTransform().TransformPosition(First.PivotLocal).Equals(Hinge,.001))) return false;

    auto* Wall=NewObject<UBoxComponent>(F.Host);
    Wall->SetBoxExtent(FVector(12,40,10));
    Wall->SetWorldLocation(F.Origin+FVector(240,0,220));
    Wall->SetCollisionProfileName(TEXT("BlockAll"));
    Wall->RegisterComponent();
    FTreeMotionSample Blocked;
    const bool bHit=Log->Motion()->PlanMotionSegment(.5,*F.Config,F.Center,SphereCm,F.Input.Bodies,Blocked) &&
        Blocked.Next.Block==ETreeBlock::Obstacle && Blocked.End.Equals(Blocked.Begin) && Blocked.TravelCm==0.;
    Wall->DestroyComponent();
    if (!Test.TestTrue(TEXT("A wall only inside the remaining arc stops the whole sweep"),bHit)) return false;

    auto& Owner=F.Trees->GetCheckpointParticipant();
    const CaptureBarrier Barrier{17,0,5,6,7,F.Now};
    const DomainVersion Version[]{Owner.GetVersion()};
    const EntityVersion Entities[]{{1000,1,EntityState::Present,true},{1001,1,EntityState::Present,false}};
    const CheckpointManifest Manifest{Barrier,1,Version,Entities};
    const RestoreKey Target{17,5,8,1,10};
    FreezeProof Proof;
    if (!Test.TestTrue(TEXT("Freeze during the fall"),Owner.FreezeForCapture(Barrier,Proof)==StepResult::Done))
        return false;
    const auto Captured=Owner.CaptureCheckpointValue(Manifest,Proof);
    Owner.ReleaseFreeze(Barrier);
    TArray<uint8> Bytes;
    if (!Test.TestTrue(TEXT("Encode the live hinge pose"),Captured && FTreeCheckpointValue::Encode(*Captured,Bytes)))
        return false;
    const auto Saved=FTreeCheckpointValue::Decode(Bytes);
    const auto Group=F.Input.Group;
    const auto Revision=F.Revision;
    auto Land=[&](){
        auto* Wood=F.Find(1001);
        if (!Wood) return false;
        for (int32 I=0;I<36;++I)
        {
            const auto Mode=Wood->Motion()->CaptureMotion().Mode;
            if (Mode==ETreeMotion::Settled) return true;
            if (Mode==ETreeMotion::Fall &&
                !Wood->GetActorTransform().TransformPosition(First.PivotLocal).Equals(Hinge,.001)) return false;
            if (!F.Advance() || Wood->Motion()->CaptureMotion().Block!=ETreeBlock::None) return false;
        }
        return false;
    };
    if (!Test.TestTrue(TEXT("The radial drop clears its own stump and reaches the floor"),Land())) return false;
    const auto End=Log->GetActorTransform();
    const auto Key=Log->CaptureMaterial().Key;
    const auto Foot=End.TransformPosition(FVector(0,0,BaseCm));
    Test.TestTrue(TEXT("The drop retracts inward and retains clearance beyond the stump"),
        Foot.X<Hinge.X && Foot.X-F.Origin.X>F.Config->RadiusCm+F.Config->CollisionToleranceCm);

    // Move the near end close enough for a real radial sweep to enter its own stump.
    const auto Near=F.Origin+FVector(F.Config->RadiusCm+.1,0,65);
    Log->SetActorLocation(End.GetLocation()+Near-Foot);
    Log->Motion()->CommitMotionSegment({ETreeMotion::Drop});
    FTreeMotionSample Contact;
    Test.TestTrue(TEXT("A genuine same-lineage obstruction still blocks the radial drop"),
        Log->Motion()->PlanMotionSegment(.2,*F.Config,F.Center,SphereCm,F.Input.Bodies,Contact) &&
        Contact.Next.Block==ETreeBlock::Obstacle && Contact.End.Equals(Contact.Begin) && Contact.TravelCm==0.);

    if (!Test.TestTrue(TEXT("Rebuild the two collision bodies from the mid-fall checkpoint"),
        Saved && Owner.ValidateCheckpointValue(*Saved,Manifest,Target) && Owner.CancelAndDrain(Target)==StepResult::Done &&
        Owner.RestoreCheckpointValue(*Saved,Manifest,Target)==StepResult::Done &&
        Owner.RebuildBindings(Target)==StepResult::Done)) return false;
    F.Now=Barrier.logicalWorldSeconds;
    F.Input.Group=Group;
    F.Input.Recovery=Target.recoveryGeneration;
    F.Revision=Revision;
    return Test.TestTrue(TEXT("The restored hinge reaches the same landing pose and material revision"),
        Land() && F.Find(1001)->GetActorTransform().Equals(End,.001) && F.Find(1001)->CaptureMaterial().Key==Key);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeFractureCheck,"UEgame.B08.World.FractureMotion",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FTreeFractureCheck::RunTest(const FString&)
{
    if (!CheckRiderSupport(*this)) return false;
    if (!CheckRadialLanding(*this) || !CheckHighCutSweep(*this)) return false;
    if (!CheckTiltedHinge(*this,.8) || !CheckTiltedHinge(*this,-.8)) return false;
    {
        FTreeWorldFixture Passage;
        if (!TestTrue(TEXT("Fell a trunk for the passage check"),FellOnSphere(Passage,18000.,0.)) ||
            !TreePassage::Check(*this,Passage)) return false;
    }
    FTreeWorldFixture F;
    if (!TestTrue(TEXT("Three separately accepted strokes create a stump and a log"),
        F.Open() && F.Fell() && F.Find()->CaptureMaterial().Wood.kind==experiment::TimberKind::Stump &&
        F.Find(1001)->CaptureMaterial().Wood.kind==experiment::TimberKind::Log)) return false;
    auto* Log=F.Find(1001);
    const auto Cut=F.ReadAudio();
    TestTrue(TEXT("The third committed cut fractures the standing tree exactly once"),
        Cut.Events.Num()==4 && Cut.Events.Last().Cue==WorldAudioCueId(EWorldAudioCue::TreeBreak));
    const auto Key=Log->CaptureMaterial().Key;
    const auto Begin=Log->GetActorTransform();
    const auto A=F.Origin+FVector(160,-180,260),B=A+FVector(0,360,0);
    F.Input.Seconds=1.;
    F.Input.Bodies.Add({{17,25,1,1,0},{A,A+FVector(0,0,60),30},{B,B+FVector(0,0,60),30},nullptr});
    TestTrue(TEXT("A moving capsule crosses the rotating log only between endpoints"),
        F.Advance() && Log->Motion()->CaptureMotion().Block==ETreeBlock::Character &&
        Log->GetActorTransform().Equals(Begin) && Log->CaptureMaterial().Key==Key);
    F.Input.Bodies[0].Support=Log->Geometry();
    TestTrue(TEXT("The supporting log stays still without moving its rider"),F.Advance() &&
        Log->Motion()->CaptureMotion().Block==ETreeBlock::Supporting && Log->GetActorTransform().Equals(Begin));
    F.Input.Bodies.Reset();
    F.Input.Seconds=.2;
    TestTrue(TEXT("Only a new committed world interval can resume the fall"),
        F.Advance() && !Log->GetActorTransform().Equals(Begin) && Log->CaptureMaterial().Key.poseRevision==Key.poseRevision+1);
    TestTrue(TEXT("Revisit retires the log while keeping the original stump"),
        F.Trees->RetireLogs() && !F.Find(1001) && F.Find() && F.Find()->CaptureMaterial().Wood.kind==experiment::TimberKind::Stump);
    TestTrue(TEXT("Blocked movement, unsupported fall and retirement are not impacts"),
        F.ReadAudio().Events.IsEmpty());
    F.Trees->ClearForest();
    FTreeWorldFixture Pair;
    if (!TestTrue(TEXT("Two logs share one world interval"),Pair.Open(true) && Pair.Fell() && Pair.Find(1002) &&
        Pair.Find(1003))) return false;
    auto* ATree=Pair.Find(1002);
    Pair.Trees->DiscardPendingAudio();
    auto* BTree=Pair.Find(1003);
    auto Left=ATree->Motion()->CaptureMotion(),Right=BTree->Motion()->CaptureMotion();
    Left.Direction=FVector::RightVector;
    Right.Direction=-FVector::RightVector;
    ATree->Motion()->CommitMotionSegment(Left);
    BTree->Motion()->CommitMotionSegment(Right);
    const auto BeforeA=ATree->GetActorTransform(),BeforeB=BTree->GetActorTransform();
    TestTrue(TEXT("Two currently clear falls cannot sweep through each other on a shared prefix"),
        Pair.Advance() && ATree->GetActorTransform().Equals(BeforeA) && BTree->GetActorTransform().Equals(BeforeB) &&
        ATree->Motion()->CaptureMotion().Block==ETreeBlock::Obstacle &&
        BTree->Motion()->CaptureMotion().Block==ETreeBlock::Obstacle);
    BTree->Motion()->StopMotion();
    const auto Landing=Pair.Origin+FVector(600,0,0);
    ATree->SetActorLocation(Landing-FVector(0,0,92));
    ATree->Motion()->CommitMotionSegment({ETreeMotion::Drop});
    Pair.Input.Seconds=.3;
    TestTrue(TEXT("The ideal sphere alone is not a supporting body"),Pair.Advance() &&
        ATree->Motion()->CaptureMotion().Block==ETreeBlock::Unresolved);
    TestTrue(TEXT("A dropped queue and a failed support search remain silent"),Pair.ReadAudio().Events.IsEmpty());
    auto* Floor=NewObject<UBoxComponent>(Pair.Host);
    Floor->SetBoxExtent(FVector(150,150,10));
    Floor->SetWorldLocation(Landing-FVector(0,0,10));
    Floor->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->RegisterComponent();
    TestTrue(TEXT("Only a supporting sweep against real terrain settles the log"),Pair.Advance() &&
        ATree->Motion()->CaptureMotion().Mode==ETreeMotion::Settled);
    const auto Impact=Pair.ReadAudio();
    TestTrue(TEXT("One real floor contact plays at its hit point and settled wood stays quiet"),
        Impact.Events.Num()==1 && Impact.Events[0].Cue==WorldAudioCueId(EWorldAudioCue::FallenImpact) &&
        FVector::Dist(Impact.Events[0].Position,Landing)<45. && Pair.Advance() && Pair.ReadAudio().Events.IsEmpty());
    Pair.Trees->ClearForest();
    FTreeWorldFixture Skip;
    TestTrue(TEXT("Settlement and return leases cannot inherit old short sounds"),
        Skip.Open() && Skip.Fell() && Skip.Trees->BindDriver(1,2) && Skip.ReadAudio().Events.IsEmpty() &&
        Skip.Trees->BindDriver(2,3) && Skip.ReadAudio({17,2,0}).Events.IsEmpty());
    return true;
}
#endif
