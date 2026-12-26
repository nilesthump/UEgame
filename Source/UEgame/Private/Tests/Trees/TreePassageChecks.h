#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Trees/TreeWorldFixture.h"
#include "World/Player/ExperimentCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Misc/AutomationTest.h"

namespace TreePassage
{
inline bool CutAndProbe(FAutomationTestBase& Test,FTreeWorldFixture& F,uint64 Entity,bool bRecut)
{
    using experiment::TimberKind;
    auto* Log=F.Find(Entity);
    if (!Test.TestTrue(TEXT("Cut the live log at its current pose"),Log!=nullptr)) return false;
    const FTransform Pose=Log->GetActorTransform();
    const FVector Axis=Pose.GetUnitAxis(EAxis::Z);
    const FVector Across=Pose.GetUnitAxis(EAxis::Y);
    const auto& Wood=Log->CaptureMaterial().Wood;
    const double Base=Wood.base,Top=Wood.top,MidCm=(Base+Top)*50.;
    const uint64 Lineage=Wood.lineage;
    const FVector Mid=Pose.TransformPosition(FVector(0,0,MidCm));
    const auto StumpKey=F.Find()->CaptureMaterial().Key;
    const auto LogKey=Log->CaptureMaterial().Key;
    FSphericalObstacleUpdate Obstacle;
    if (!Test.TestTrue(TEXT("The trunk rests across the path, with local X pointing down"),
        Log->Motion()->CaptureMotion().Mode==ETreeMotion::Settled && Wood.kind==TimberKind::Log &&
        Pose.GetUnitAxis(EAxis::X).Equals(-FVector::UpVector,.00001) &&
        F.Trees->ResolveObstacle(LogKey,Obstacle) && Obstacle.Source==Log->Geometry())) return false;

    // A stump can prevent the near segment from translating. Check the same
    // three tracks before and after cutting, including both one-sided openings.
    const auto* Body=GetDefault<AExperimentCharacter>()->GetCapsuleComponent();
    const auto Capsule=Body->GetCollisionShape();
    const auto Channel=Body->GetCollisionObjectType();
    const FCollisionResponseParams Response(Body->GetCollisionResponseToChannels());
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(TreePassage),false);
    const double Radius=Body->GetScaledCapsuleRadius(),HalfHeight=Body->GetScaledCapsuleHalfHeight();
    const FVector Span=Across*(F.Config->RadiusCm+Radius+1.);
    const FVector Center(Mid.X,Mid.Y,F.Origin.Z+HalfHeight+2.);
    const double Shift=F.Config->SeparationCm*.5;
    const double Tracks[]={0.,Shift,-Shift};
    auto Blocked=[&](FVector At,FHitResult& Hit){
        return F.World->SweepSingleByChannel(Hit,At-Span,At+Span,FQuat::Identity,Channel,Capsule,Params,Response);
    };
    for (const double Offset:Tracks)
    {
        const FVector At=Center+Axis*Offset;
        FHitResult Hit;
        if (!Test.TestTrue(TEXT("The original log stops a full player capsule on each crossing"),
            Blocked(At,Hit) && !Hit.bStartPenetrating && Hit.GetComponent()==Log->Geometry())) return false;
        for (const FVector& Point:{At-Span,At,At+Span})
        {
            FHitResult Ground;
            const FVector Feet=Point-FVector::UpVector*HalfHeight;
            if (!Test.TestTrue(TEXT("The entire crossing stays over the fixture floor"),
                F.World->LineTraceSingleByChannel(Ground,Feet,Feet-FVector::UpVector*4.,ECC_Visibility,
                    FCollisionQueryParams(SCENE_QUERY_STAT(TreePassageFloor),false,Log)) &&
                Ground.GetActor()==F.Host && FMath::IsNearlyEqual(Ground.ImpactPoint.Z,F.Origin.Z,.01))) return false;
        }
    }

    const uint64 FirstChild=F.Next;
    F.Input.Cut=&F.Weapon;
    F.Input.bVertical=true;
    F.Input.LockedForward=Across;
    auto Point=[&](double Front,double Y){return Pose.TransformPosition(FVector(Front-4.,Y,MidCm));};
    uint64 Opening=0;
    for (const double End:{-12.,4.,20.})
    {
        F.Input.SwordStart={Point(-36,-60),Point(-36,60),4};
        F.Input.SwordEnd={Point(End,-60),Point(End,60),4};
        if (!Test.TestTrue(FString::Printf(TEXT("Commit vertical stroke %llu into the same opening"),
            uint64(F.Weapon.Action.serial)),F.Advance() && F.Weapon.Entries.size()==1 &&
            (!Opening || F.Weapon.Entries[0].CutId==Opening) &&
            FMath::IsNearlyEqual(F.Weapon.Entries[0].UsedCm,16.,.001))) return false;
        Opening=F.Weapon.Entries[0].CutId;
        F.Weapon.Entries.clear();
        ++F.Weapon.Action.serial;
    }
    F.Input.Cut=nullptr;
    F.Input.bVertical=false;
    auto* Left=F.Find(FirstChild);
    auto* Right=F.Find(FirstChild+1);
    if (!Test.TestTrue(TEXT("Only the two new logs replace the old obstacle and the stump survives"),
        Left && Right && F.Next==FirstChild+2 && !F.Find(LogKey.entity) && !F.Trees->ResolveObstacle(LogKey,Obstacle) &&
        F.Find() && F.Find()->CaptureMaterial().Wood.kind==TimberKind::Stump &&
        F.Trees->ResolveObstacle(StumpKey,Obstacle) && Obstacle.Source==F.Find()->Geometry())) return false;
    const auto& L=Left->CaptureMaterial().Wood;
    const auto& R=Right->CaptureMaterial().Wood;
    if (!Test.TestTrue(TEXT("Both pieces retain the lineage and meet on the actual cut plane"),
        L.kind==TimberKind::Log && R.kind==TimberKind::Log && L.lineage==Lineage && R.lineage==Lineage &&
        L.base==Base && R.top==Top && L.top==R.base && FMath::IsNearlyEqual(100.*L.top,MidCm,.001) &&
        Left->GetActorTransform().Equals(Pose,.001) && Right->GetActorTransform().Equals(Pose,.001))) return false;
    const auto NearKey=Left->CaptureMaterial().Key;
    const double Step=F.Input.Seconds;
    for (int32 I=0;I<40;++I)
    {
        // The production clock subtracts adjacent timestamps. In the
        // second half also cover cancellation at a nonzero world age.
        if (I==20) F.Input.Seconds=(128.+Step)-128.;
        if (!Test.TestTrue(TEXT("Advance both pieces through the normal motion driver"),F.Advance())) return false;
        if (!bRecut && !Test.TestTrue(TEXT("A blocked retry never publishes a phantom pose"),
            Left->CaptureMaterial().Key==NearKey && Left->GetActorTransform().Equals(Pose,1.e-8) &&
            Left->Motion()->CaptureMotion().Block==ETreeBlock::Obstacle)) return false;
    }
    F.Input.Seconds=Step;
    auto Edge=[&](ATreeMaterialActor& Part,double Sign,double& Reach){
        const auto Key=Part.CaptureMaterial().Key;
        if (!F.Trees->ResolveObstacle(Key,Obstacle) || Obstacle.Source!=Part.Geometry() ||
            Obstacle.WorldVertices.IsEmpty() || Obstacle.Indices.IsEmpty() || Obstacle.PoseRevision!=Key.poseRevision)
            return false;
        Reach=MAX_dbl;
        for (const auto& Vertex:Obstacle.WorldVertices)
            Reach=FMath::Min(Reach,Sign*Axis.Dot(Vertex-Mid));
        return true;
    };
    double NearCm{},FarCm{};
    if (!Test.TestTrue(TEXT("Both installed end caps resolve at their latest poses"),
        Edge(*Left,-1.,NearCm) && Edge(*Right,1.,FarCm))) return false;
    int32 Clear=0;
    bool bCenterClear=false;
    for (const double Offset:Tracks)
    {
        FHitResult Hit;
        if (!Blocked(Center+Axis*Offset,Hit))
        {
            ++Clear;
            if (Offset==0.) bCenterClear=true;
        }
        else if (!Test.TestTrue(TEXT("Only a new segment can still obstruct this crossing"),
            !Hit.bStartPenetrating && (Hit.GetComponent()==Left->Geometry() || Hit.GetComponent()==Right->Geometry())))
            return false;
    }
    Test.AddInfo(FString::Printf(TEXT("Tree passage entity=%llu midpointX=%.3fcm capsule=%.2fx%.2fcm ")
        TEXT("radius/half-height limit=%.2fcm near=%.3f far=%.3f gap=%.3fcm blocks=%d/%d clear=%d/3 center=%d"),
        Entity,Mid.X-F.Origin.X,Radius,HalfHeight,F.Config->SeparationCm,NearCm,FarCm,NearCm+FarCm,
        int32(Left->Motion()->CaptureMotion().Block),int32(Right->Motion()->CaptureMotion().Block),Clear,
        int32(bCenterClear)));
    const double Tolerance=F.Config->CollisionToleranceCm;
    if (!Test.TestTrue(TEXT("Neither installed cap moves farther than the separation allowance"),
        NearCm>=-Tolerance && FarCm>=-Tolerance && FMath::Max(NearCm,FarCm)<=F.Config->SeparationCm+Tolerance))
        return false;
    if (!bRecut)
        return Test.TestTrue(TEXT("The far piece moves out but the first gap still blocks the player"),
            FMath::IsNearlyEqual(FarCm,F.Config->SeparationCm,Tolerance) && NearCm+FarCm<2.*Radius && Clear==0);
    return Test.TestTrue(TEXT("A second cut opens a full player crossing through its original midpoint"),
        NearCm+FarCm>=2.*Radius && bCenterClear);
}

inline bool Check(FAutomationTestBase& Test,FTreeWorldFixture& F)
{
    auto* Log=F.Find(1001);
    for (int32 I=0;I<36 && Log->Motion()->CaptureMotion().Mode!=ETreeMotion::Settled;++I)
        if (!Test.TestTrue(TEXT("Advance the full trunk onto the floor"),F.Advance())) return false;
    const auto StumpKey=F.Find()->CaptureMaterial().Key;
    const uint64 FirstChild=F.Next;
    if (!CutAndProbe(Test,F,1001,false)) return false;
    const auto NearKey=F.Find(FirstChild)->CaptureMaterial().Key;
    // Select the middle of the displaced far piece, not the first opening.
    if (!CutAndProbe(Test,F,FirstChild+1,true)) return false;
    FSphericalObstacleUpdate Obstacle;
    for (const auto& Old:{StumpKey,NearKey})
    {
        auto* Current=F.Find(Old.entity);
        if (!Current) { Test.AddError(TEXT("Missing original tree entity")); return false; }
        const auto Key=Current->CaptureMaterial().Key;
        const auto Motion=Current->Motion()->CaptureMotion();
        const bool bResolved=F.Trees->ResolveObstacle(Key,Obstacle);
        Test.AddInfo(FString::Printf(TEXT("Tree retained entity=%llu generation=%llu/%llu geometry=%llu/%llu ")
            TEXT("pose=%llu/%llu resolved=%d matches=%d mode=%d block=%d remaining=%.5f"),
            uint64(Old.entity),uint64(Old.generation),uint64(Key.generation),uint64(Old.geometryRevision),
            uint64(Key.geometryRevision),uint64(Old.poseRevision),uint64(Key.poseRevision),int32(bResolved),
            int32(bResolved && Obstacle.Source==Current->Geometry()),int32(Motion.Mode),int32(Motion.Block),Motion.Remaining));
    }
    return Test.TestTrue(TEXT("The original stump and the near piece still have installed collision"),
        F.Find() && F.Trees->ResolveObstacle(StumpKey,Obstacle) && Obstacle.Source==F.Find()->Geometry() &&
        F.Find(FirstChild) && F.Trees->ResolveObstacle(NearKey,Obstacle) &&
        Obstacle.Source==F.Find(FirstChild)->Geometry());
}
}
#endif
