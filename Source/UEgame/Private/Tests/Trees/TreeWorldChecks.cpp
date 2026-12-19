#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Trees/TreeWorldFixture.h"
#include "Components/BoxComponent.h"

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
    if (!TestTrue(TEXT("A trace enters the cut but still hits the uncut bark just above it"),
        F.Commit() && F.Ray(100,Reach) && FMath::Abs(Reach+12)<.1 && F.Ray(108,Reach) &&
        FMath::Abs(Reach+28)<.1 && F.Weapon.Entries.size()==1 && F.PreparedRegions>=3 &&
        FMath::IsNearlyEqual(F.Weapon.Entries[0].UsedCm,16.,.001))) return false;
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
    TestTrue(TEXT("A fresh prefix publishes all participants once"),
        F.Advance() && F.Revision==2 && F.Weapon.Entries.size()==2 &&
        F.Find()->Geometry()!=First && F.Find(1001)->Geometry()!=Second && !F.Commit() && F.Revision==2);
    F.Trees->FailNextNavigationForTest();
    ++F.Weapon.Action.serial;
    F.Weapon.Entries.clear();
    F.Blade(-36,4);
    TestTrue(TEXT("Failed notification closes the next interval without undoing a committed one"),
        F.Advance() && F.Revision==3 && !F.Trees->IsForestReady() && !F.Prepare() && F.Weapon.Entries.size()==2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeFractureCheck,"UEgame.B08.World.FractureMotion",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FTreeFractureCheck::RunTest(const FString&)
{
    FTreeWorldFixture F;
    if (!TestTrue(TEXT("Three separately accepted strokes create a stump and a log"),
        F.Open() && F.Fell() && F.Find()->CaptureMaterial().Wood.kind==experiment::TimberKind::Stump &&
        F.Find(1001)->CaptureMaterial().Wood.kind==experiment::TimberKind::Log)) return false;
    auto* Log=F.Find(1001);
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
    F.Trees->ClearForest();
    FTreeWorldFixture Pair;
    if (!TestTrue(TEXT("Two logs share one world interval"),Pair.Open(true) && Pair.Fell() && Pair.Find(1002) &&
        Pair.Find(1003))) return false;
    auto* ATree=Pair.Find(1002);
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
    auto* Floor=NewObject<UBoxComponent>(Pair.Host);
    Floor->SetBoxExtent(FVector(150,150,10));
    Floor->SetWorldLocation(Landing-FVector(0,0,10));
    Floor->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->RegisterComponent();
    TestTrue(TEXT("Only a supporting sweep against real terrain settles the log"),Pair.Advance() &&
        ATree->Motion()->CaptureMotion().Mode==ETreeMotion::Settled);
    return true;
}
#endif
