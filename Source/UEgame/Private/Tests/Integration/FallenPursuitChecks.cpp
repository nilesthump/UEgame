#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Goblin/GoblinFixture.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/WeaponCutProgress.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "World/Goblin/GoblinBehaviorComponent.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeMotionComponent.h"
#include "World/Trees/TreeWorldComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFallenPursuitCheck,"UEgame.B04.Navigation.FallenPursuit",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
class FFallenPursuit final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TSharedRef<FGoblinFixture> Fixture;
    TWeakObjectPtr<AGoblinCharacter> Hunter;
    TWeakObjectPtr<UTreeWorldComponent> Trees;
    TWeakObjectPtr<UTreeGeometryConfig> WoodConfig;
    TWeakObjectPtr<UEnvironmentWorldComponent> Environment;
    FCombatEnvironmentPort Port;
    FCombatEnvironmentSpan Span;
    FTransform Trunk=FTransform::Identity;
    FVector Previous{};
    FNavPathSharedPtr OldPath;
    uint64 NextEntity=1000,OldGoal{},OldRevision{},InitialPose{};
    double Deadline{},OldCross{},ActualCross{},FirstDistance{};
    int32 MotionSteps{};
    enum class EPhase { Plant, Prepare, Pursue, Fall, Rebuild, Detour };
    EPhase Phase=EPhase::Plant;
    bool bNewRoute{},bCrossed{};

    bool Fail(const TCHAR* Why)
    {
        const auto& F=Fixture.Get();
        const auto* Hero=F.Hero->PlayerMovement();
        const auto* Agent=Hunter.IsValid() ? Hunter->Motion() : nullptr;
        Test.AddError(FString::Printf(TEXT("Fallen pursuit phase=%d motion=%d nav=%d published=%llu play=%d ")
            TEXT("hero(mode=%d grounded=%d controlled=%d physicsWithoutController=%d) ")
            TEXT("hunter(mode=%d grounded=%d range=%.1f oldGoal=%llu goal=%llu newRoute=%d crossed=%d): %s"),
            int32(Phase),MotionSteps,int32(F.Navigation->GetBuildStatus()),F.Navigation->GetPublishedRevision(),int32(F.bPlay),
            int32(Hero->MovementMode),int32(Hero->IsMotionGrounded()),int32(F.Hero->GetController()!=nullptr),
            int32(Hero->bRunPhysicsWithNoController),Agent ? int32(Agent->MovementMode) : -1,
            int32(Agent && Agent->IsMotionGrounded()),
            Agent ? FVector::Dist(Hunter->GetActorLocation(),F.Hero->GetActorLocation()) : -1.,
            OldGoal,Agent ? Hunter->Behavior->State().GoalRevision : uint64(0),int32(bNewRoute),int32(bCrossed),Why));
        return true;
    }

    bool PlantTree()
    {
        auto& F=Fixture.Get();
        auto* Nav=F.Navigation;
        const FVector Hero=F.Hero->GetActorLocation();
        for (auto* Candidate:F.Encounter->GetGoblins())
        {
            const double Distance=FVector::Dist(Candidate->GetActorLocation(),Hero);
            if (!Hunter.IsValid() || Distance<FirstDistance)
            {
                FirstDistance=Distance;
                Hunter=Cast<AGoblinCharacter>(Candidate);
            }
        }
        if (!Hunter.IsValid() || FirstDistance<1000.) return false;
        // Local +X is the fall direction. The chase crosses the trunk's
        // transverse plane from negative to positive local Y.
        const auto* Frame=F.Root->GetResolvedFrame();
        if (!Frame) return false;
        const FVector Center=Nav->GetSphereCenterCm();
        const FVector Lane=Hunter->GetActorLocation()-Hero;
        const FVector Mid=Hero+Lane*.5;
        const FVector Side=FVector::CrossProduct(Mid-Center,Lane).GetSafeNormal();
        const FVector Up=(Mid-Side*135.-Center).GetSafeNormal();
        const FVector Ground=Center+Up*(Frame->radiusMeters*100.);
        FHitResult Hit;
        if (!F.World->LineTraceSingleByObjectType(Hit,Ground+Up*200.,Ground-Up*200.,
            FCollisionObjectQueryParams(ECC_WorldStatic)) || Hit.GetComponent()!=F.Root->GetSurface()) return false;
        Trunk=FTransform(FRotationMatrix::MakeFromZX(Up,Side).ToQuat(),Hit.ImpactPoint);
        Trees=NewObject<UTreeWorldComponent>(F.Root);
        Environment=NewObject<UEnvironmentWorldComponent>(F.Root);
        F.Root->AddInstanceComponent(Trees.Get());
        F.Root->AddInstanceComponent(Environment.Get());
        Trees->RegisterComponent();
        Environment->RegisterComponent();
        const TArray<FTransform> Sites{Trunk};
        const auto Binding=Nav->GetBinding();
        Span.Run=Binding.Run;
        Span.Recovery=Binding.WorldGeneration;
        Span.Step=Span.Group=1;
        Span.Seconds=.05;
        Span.LockedForward=Trunk.GetUnitAxis(EAxis::X);
        WoodConfig=NewObject<UTreeGeometryConfig>(F.Root);
        return Trees->ResetForest(Span.Run,Span.Recovery,Center,Frame->radiusMeters*100.,
            *WoodConfig.Get(),Sites,[this](){return NextEntity++;},Nav) &&
            !Nav->GetPublishedRevision() && Environment->BeginEpoch(Trees.Get(),NewObject<UEnvironmentConfig>(F.Root),
            {Span.Run,Span.Recovery,1,1},Center,F.Root->GetSpatialRevision(),{}) && Environment->BindCombat(Port);
    }

    bool Advance()
    {
        auto Actors=Fixture->Encounter->GetGoblins();
        Actors.Add(Fixture->Encounter->GetChild());
        Actors.Add(Fixture->Hero);
        Span.Bodies.Reset();
        for (auto* Actor:Actors)
        {
            auto* Life=Actor->FindComponentByClass<UExperimentCombatantComponent>();
            auto* Body=Actor->GetCapsuleComponent();
            if (!Life || !Body) return false;
            const auto Axis=FCombatSegment::Body(*Body);
            Span.Bodies.Add({Life->GetBinding(),Axis,Axis,Actor->GetMovementBase()});
        }
        const auto Accepted=Port.PreparePrefix(Span);
        if (!Accepted || *Accepted!=Span.Seconds || !Port.CommitPrefix(Span))
        {
            Test.AddInfo(FString::Printf(TEXT("Prefix group=%llu requested=%.6f accepted=%.6f committed=0"),
                Span.Group,Span.Seconds,Accepted ? *Accepted : -1.));
            Port.AbortPrefix();
            return false;
        }
        ++Span.Group;
        if (Trees->IsForestReady()) return true;
        Test.AddInfo(TEXT("Forest became unavailable after committing the material prefix"));
        return false;
    }

    ATreeMaterialActor* LogActor() const
    {
        return Cast<ATreeMaterialActor>(Trees->FindMaterialActor(1001));
    }

    bool Cut()
    {
        // Explicit A08 blade samples on the real A09 commit port. The
        // pursuit itself is driven by the encounter's ordinary combat tick.
        FWeaponCutProgress Blade;
        Blade.Action={{Span.Run,1,1},2};
        Blade.LimitCm=Port.CutLimitCm;
        const auto Stroke=[this](double X) {
            return FCombatSegment{Trunk.TransformPosition(FVector(X-4.,-60.,100.)),
                Trunk.TransformPosition(FVector(X-4.,160.,100.)),4.};
        };
        // Leave 1 mm of each 16 cm budget for world-to-trunk roundoff.
        for (double End:{-12.1,3.8,19.7})
        {
            Span.Cut=&Blade;
            Span.SwordStart=Stroke(-36.);
            Span.SwordEnd=Stroke(End);
            const bool bCommitted=Advance();
            Span.Cut=nullptr;
            if (!bCommitted || Blade.Entries.size()!=1 || Blade.Entries.front().UsedCm<=0.) return false;
            ++Blade.Action.serial;
            Blade.Entries.clear();
        }
        auto* Stump=Cast<ATreeMaterialActor>(Trees->FindMaterialActor(1000));
        auto* Log=LogActor();
        if (!Stump || Stump->CaptureMaterial().Wood.kind!=experiment::TimberKind::Stump ||
            !Log || Log->CaptureMaterial().Wood.kind!=experiment::TimberKind::Log ||
            Log->Motion()->CaptureMotion().Mode!=ETreeMotion::Fall) return false;
        InitialPose=Log->CaptureMaterial().Key.poseRevision;
        return true;
    }

    // A blocked translation retains the last committed pose. Inspect the
    // installed Chaos bodies there, without changing any collision responses.
    void InspectBlockedDrop(ATreeMaterialActor& Log) const
    {
        auto* Body=Log.Geometry();
        auto* Stump=Cast<ATreeMaterialActor>(Trees->FindMaterialActor(1000));
        if (!Body || !Stump || !Stump->Geometry() || !WoodConfig.IsValid()) return;
        const auto& Wood=Log.CaptureMaterial().Wood;
        const FVector Mid=Log.GetActorTransform().TransformPosition(FVector(0.,0.,(Wood.base+Wood.top)*50.));
        const FVector Center=Fixture->Navigation->GetSphereCenterCm();
        const FVector Step=(Center-Mid).GetSafeNormal()*(Span.Seconds*WoodConfig->DropCmPerSecond);
        const auto Bounds=[this](const UTreeGeometryComponent& Part)
        {
            FBox Box(ForceInit);
            for (const auto& Hull:Part.CollisionSnapshot().Hulls)
                for (const FVector& Vertex:Hull.LocalCm)
                    Box+=Trunk.InverseTransformPosition(Part.GetComponentTransform().TransformPosition(Vertex));
            return Box;
        };
        const auto Timber=Bounds(*Body), Base=Bounds(*Stump->Geometry());
        const double Gap=Timber.Min.X-Base.Max.X;
        const FVector Local=Trunk.InverseTransformVectorNoScale(Step);
        Test.AddInfo(FString::Printf(TEXT("Drop probe cm: radius=%.2f bottom=%.4f stumpTop=%.4f ")
            TEXT("stepX=%.5f stepZ=%.5f stumpGapX=%.5f projectedGapX=%.5f"),
            FVector::Dist(Trunk.GetLocation(),Center),Timber.Min.Z,Base.Max.Z,Local.X,Local.Z,Gap,Gap+Local.X));
        FComponentQueryParams Query(SCENE_QUERY_STAT(FallenPursuitDrop),&Log);
        Query.bFindInitialOverlaps=true;
        Query.bTraceComplex=false;
        const auto From=Body->GetComponentLocation();
        TArray<FHitResult> Hits;
        Fixture->World->ComponentSweepMulti(Hits,Body,From,From+Step,Body->GetComponentQuat(),Query);
        for (const auto& Hit:Hits)
        {
            if (!Hit.bBlockingHit) continue;
            const TCHAR* Kind=Hit.GetComponent()==Stump->Geometry() ? TEXT("stump") :
                Hit.GetComponent()==Fixture->Root->GetSurface() ? TEXT("terrain") :
                Cast<ACharacter>(Hit.GetActor()) ? TEXT("character") : TEXT("other");
            Test.AddInfo(FString::Printf(TEXT("Drop sweep: kind=%s actor=%s component=%s time=%.6f penetrating=%d normal=%s"),
                Kind,*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),double(Hit.Time),
                int32(Hit.bStartPenetrating),*Hit.ImpactNormal.ToString()));
        }
    }

    bool MoveLog()
    {
        auto* Log=LogActor();
        if (!Log || ++MotionSteps>55) return false;
        const auto Before=Log->CaptureMaterial().Key;
        if (!Advance()) return false;
        const auto K=Log->CaptureMaterial().Key;
        auto& Nav=*Fixture->Navigation;
        const auto& State=Log->Motion()->CaptureMotion();
        const bool bCurrent=Nav.MatchesObstacle(K.entity,K.generation,K.geometryRevision,K.poseRevision);
        const bool bPrior=Nav.MatchesObstacle(Before.entity,Before.generation,Before.geometryRevision,Before.poseRevision);
        if (State.Block==ETreeBlock::None && bCurrent &&
            (Before==K || (K.poseRevision==Before.poseRevision+1 && !bPrior))) return true;
        const TCHAR* Reason=State.Block==ETreeBlock::Obstacle ? TEXT("Obstacle") :
            State.Block==ETreeBlock::Character ? TEXT("Character") :
            State.Block==ETreeBlock::Supporting ? TEXT("Supporting") :
            State.Block==ETreeBlock::Unresolved ? TEXT("Unresolved") : TEXT("None");
        Test.AddInfo(FString::Printf(TEXT("Tree mode=%d block=%s pose=%llu->%llu oldMapped=%d newMapped=%d"),
            int32(State.Mode),Reason,uint64(Before.poseRevision),uint64(K.poseRevision),int32(bPrior),int32(bCurrent)));
        if (State.Mode==ETreeMotion::Drop) InspectBlockedDrop(*Log);
        return false;
    }

    static bool Crossing(FVector A,FVector B,double& X)
    {
        if (A.Y>=0. || B.Y<0.) return false;
        X=FMath::Lerp(A.X,B.X,-A.Y/(B.Y-A.Y));
        return true;
    }

    bool CrossesLane()
    {
        const auto& Points=OldPath->GetPathPoints();
        for (int32 I=1;I<Points.Num();++I)
            if (Crossing(Trunk.InverseTransformPosition(Points[I-1].Location),
                Trunk.InverseTransformPosition(Points[I].Location),OldCross)) return OldCross>55. && OldCross<340.;
        return false;
    }

    bool VerifyObstruction() const
    {
        const auto* Log=LogActor();
        if (!Log || Log->Motion()->CaptureMotion().Mode!=ETreeMotion::Settled) return false;
        const auto K=Log->CaptureMaterial().Key;
        FHitResult Hit;
        return K.poseRevision>InitialPose &&
            Fixture->Navigation->MatchesObstacle(K.entity,K.generation,K.geometryRevision,K.poseRevision) &&
            Fixture->World->LineTraceSingleByChannel(Hit,Trunk.TransformPosition(FVector(OldCross,0.,130.)),
                Trunk.TransformPosition(FVector(OldCross,0.,-25.)),ECC_Visibility) &&
            Hit.GetComponent()==Log->Geometry();
    }

public:
    FFallenPursuit(FAutomationTestBase& InTest,TSharedRef<FGoblinFixture> InWorld)
        :Test(InTest),Fixture(MoveTemp(InWorld)),Deadline(FPlatformTime::Seconds()+75.) {}

    ~FFallenPursuit()
    {
        if (Environment.IsValid()) Environment->ResetEnvironment();
        if (Trees.IsValid()) Trees->ClearForest();
    }

    bool Update() override
    {
        auto& F=Fixture.Get();
        auto& Nav=*F.Navigation;
        if (FPlatformTime::Seconds()>Deadline) return Fail(TEXT("Timed out waiting for a route or arrival"));
        if (!F.Encounter->IsReady() || Nav.GetBuildStatus()==ESphericalNavResult::InvalidGeometry)
            return Fail(TEXT("Lost encounter or navigation geometry"));
        if (Phase==EPhase::Plant)
        {
            if (!Nav.GetPublishedRevision()) return false;
            if (!PlantTree()) return Fail(TEXT("Failed to install a standing tree beside the approach"));
            Phase=EPhase::Prepare;
            return false;
        }
        if (!Hunter.IsValid() || !Hunter->Life->IsAlive() || !Trees.IsValid() || !Environment.IsValid())
            return Fail(TEXT("Lost the original hunter or forest"));
        auto* Driver=Hunter->Driver();
        const auto Goal=Hunter->Behavior->State().GoalRevision;
        const FVector Here=Trunk.InverseTransformPosition(Hunter->GetActorLocation());
        const double Range=FVector::Dist(Hunter->GetActorLocation(),F.Hero->GetActorLocation());
        if (Phase==EPhase::Prepare)
        {
            if (!Nav.GetPublishedRevision()) return false;
            if (!Hunter->Motion()->IsMotionGrounded() || !F.Hero->PlayerMovement()->IsMotionGrounded()) return false;
            OldRevision=Nav.GetPublishedRevision();
            Test.AddInfo(FString::Printf(TEXT("Both actors grounded before pursuit on standing-tree revision %llu, range %.1f cm"),
                OldRevision,Range));
            F.bPlay=true;
            if (!Nav.MatchesObstacle(1000,1,1,1) || !F.DirectAt(*Hunter.Get()))
                return Fail(TEXT("Failed to direct the group toward the player on the standing-tree chart"));
            Phase=EPhase::Pursue;
            return false;
        }
        if (F.Encounter->ReadTarget().target!=experiment::EncounterTarget::Player || F.Executions!=1)
            return Fail(TEXT("The original player pursuit ended or was replaced"));
        if (Phase==EPhase::Pursue)
        {
            if (Here.Y>-250.) return Fail(TEXT("No active approach before the crossing"));
            if (!Driver->IsFollowing(Goal) || FirstDistance-Range<35.) return false;
            OldGoal=Goal;
            OldPath=Driver->Follower()->GetPath();
            if (!OldPath || !OldPath->IsValid() || !CrossesLane())
                return Fail(TEXT("The original live path does not cross the intended fall"));
            if (!Cut()) return Fail(TEXT("Three committed strokes did not split the trunk"));
            // Advance committed geometry without an intervening AI decision.
            // The path must be invalidated by its actual dirty-area callback,
            // before the next ordinary AI tick can retire it for other reasons.
            while (OldPath->IsValid() && LogActor() && LogActor()->Motion()->CaptureMotion().Mode!=ETreeMotion::Settled)
                if (!MoveLog()) return Fail(TEXT("The live log could not fall across the old path"));
            if (OldPath->IsValid() || Driver->IsFollowing(OldGoal) || Nav.GetPublishedRevision() ||
                Nav.GetBuildStatus()!=ESphericalNavResult::PendingBuild)
                return Fail(TEXT("The obstructed path survived the geometry commit"));
            Test.AddInfo(FString::Printf(TEXT("Hunter %llu lost goal %llu on motion step %d, old crossing %.1f cm"),
                Hunter->Life->GetBinding().Entity,OldGoal,MotionSteps,OldCross));
            Phase=EPhase::Fall;
            return false;
        }
        if (OldPath->IsValid() || Driver->IsFollowing(OldGoal))
            return Fail(TEXT("The retired pursuit resumed"));
        if (Phase==EPhase::Fall)
        {
            if (Here.Y>=0. || !LogActor()) return Fail(TEXT("Crossed before the fall completed"));
            if (LogActor()->Motion()->CaptureMotion().Mode!=ETreeMotion::Settled)
            {
                if (!MoveLog()) return Fail(TEXT("The new pose was not committed to navigation"));
                return false;
            }
            if (!VerifyObstruction()) return Fail(TEXT("No real settled-log collision on the original route"));
            Phase=EPhase::Rebuild;
        }
        if (Phase==EPhase::Rebuild)
        {
            if (Here.Y>=0.) return Fail(TEXT("Crossed before a replacement chart was published"));
            if (!Nav.GetPublishedRevision()) return false;
            if (Nav.GetPublishedRevision()<=OldRevision || !VerifyObstruction())
                return Fail(TEXT("Recast published without the settled obstacle"));
            Previous=Here;
            Phase=EPhase::Detour;
        }
        if (!Hunter->Motion()->IsMotionGrounded()) return Fail(TEXT("The hunter left the ground"));
        if (Driver->IsFollowing(Goal) && Goal>OldGoal)
        {
            const auto Path=Driver->Follower()->GetPath();
            if (Path && Path!=OldPath && Path->IsValid()) bNewRoute=true;
        }
        if (Crossing(Previous,Here,ActualCross))
        {
            const auto* Log=LogActor();
            FSphericalObstacleUpdate Hull;
            if (!Log || !Trees->ResolveObstacle(Log->CaptureMaterial().Key,Hull) || Hull.WorldVertices.IsEmpty())
                return Fail(TEXT("Lost the actual obstacle at crossing"));
            FBox Bounds(ForceInit);
            for (const auto& Point:Hull.WorldVertices) Bounds+=Trunk.InverseTransformPosition(Point);
            const double Radius=Hunter->GetCapsuleComponent()->GetScaledCapsuleRadius();
            if (!bNewRoute || (ActualCross>Bounds.Min.X-Radius+2. && ActualCross<Bounds.Max.X+Radius-2.))
                return Fail(TEXT("The hunter crossed the log instead of routing around an end"));
            bCrossed=true;
        }
        Previous=Here;
        if (Range>F.Config->ClubReachCm) return false;
        if (!bCrossed || !VerifyObstruction() || Driver->GetPawn()!=Hunter.Get())
            return Fail(TEXT("Arrival lacked a real detour around the persistent log"));
        Test.AddInfo(FString::Printf(TEXT("Recast %llu -> %llu, new goal %llu, actual crossing %.1f cm, player range %.1f cm"),
            OldRevision,Nav.GetPublishedRevision(),Goal,ActualCross,Range));
        return true;
    }
};
}

bool FFallenPursuitCheck::RunTest(const FString&)
{
    const auto F=MakeShared<FGoblinFixture>();
    if (!TestTrue(TEXT("Start the five-goblin encounter with real Recast"),F->Open())) return false;
    // The isolated world spawns the player without a controller. BindMotionContext
    // starts in falling mode, so let CharacterMovement find the real floor before
    // admitting the first attack. This does not grant any input or teleport the pawn.
    F->Hero->PlayerMovement()->bRunPhysicsWithNoController=true;
    // Keep melee damage outside the measured approach without changing movement.
    F->Config->FirstStrikeSeconds=120.;
    ADD_LATENT_AUTOMATION_COMMAND(FFallenPursuit(*this,F));
    return true;
}
#endif
