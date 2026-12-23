#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentProjectile.h"
#include "Combat/ExperimentWeapon.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Combat/CombatSpan.h"

bool UExperimentCombatWorldComponent::CollectEvents(const FCombatSpan& Span,TArray<FCombatEvent>& Events,double& TravelCm)
{
    auto ClearToContact=[&](const FCombatMember& Attacker,const FCombatSegment& Segment,FVector Point,double T)
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(CombatMeleeSpace),true,Attacker.Character.Get());
        for (const auto& Member:Members)
        {
            if (Member.bStory) Query.AddIgnoredComponent(Member.StoryContact.Get());
            else Query.AddIgnoredActor(Member.Character.Get());
        }
        FCollisionObjectQueryParams Solids(ECC_WorldStatic);
        Solids.AddObjectTypesToQuery(ECC_WorldDynamic);
        const auto Shape=FCollisionShape::MakeSphere(float(Segment.Radius));
        auto Blocked=[&](FVector From,FVector To){
            return GetWorld()->SweepTestByObjectType(From,To,FQuat::Identity,Solids,Shape,Query);
        };
        return !Blocked(Span.Center(Attacker,T),Segment.A) && !Blocked(Segment.A,Point);
    };
    for (int32 I=0;I<Members.Num();++I)
    {
        auto& M=Members[I];
        if (!M.Weapon.IsValid() || !M.Vital->IsAlive()) continue;
        const auto& W=M.Weapon->ReadWeapon();
        const bool bPunch=M.Unarmed.Phase && M.Unarmed.Phase()==ECombatAttackPhase::Active;
        if (M.Weapon->Phase()!=ECombatAttackPhase::Active && !bPunch) continue;
        auto WeaponAt=[&](double T){
            return bPunch ? M.Unarmed.Sample(Span.Center(M,T),Span.Seconds*T) :
                M.Weapon->SampleMotion(Span.Center(M,T),Span.Seconds*T);
        };
        const double Travel=Span.Travel(M)+(bPunch ? M.Unarmed.TravelBound(Span.Seconds) :
            M.Weapon->AngularTravel(Span.Seconds));
        for (int32 J=0;J<Members.Num();++J)
        {
            const auto& Other=Members[J];
            if (I==J || Other.bStory || !Other.Vital->IsAlive()) continue;
            const double Bound=Travel+Span.Travel(Other);
            auto BodyAt=[&](double T){return Span.Body(Other,T);};
            TravelCm=FMath::Max(TravelCm,Bound);
            if (const auto T=FCombatContactSampler::RefineFirstContact(WeaponAt,BodyAt,Bound,Settings->ContactToleranceCm))
            {
                const auto Weapon=WeaponAt(*T),Target=BodyAt(*T);
                FVector Point,BodyPoint;
                FMath::SegmentDistToSegmentSafe(Weapon.A,Weapon.B,Target.A,Target.B,Point,BodyPoint);
                if (ClearToContact(M,Weapon,Point,*T)) Events.Add({*T,I,J,false,nullptr,{}});
            }
            if (W.bClub || !Other.Weapon.IsValid() || Other.Weapon->Phase()!=ECombatAttackPhase::Active) continue;
            auto ClubAt=[&](double T){return Other.Weapon->SampleMotion(Span.Center(Other,T),Span.Seconds*T);};
            const double PairTravel=Bound+Other.Weapon->AngularTravel(Span.Seconds);
            TravelCm=FMath::Max(TravelCm,PairTravel);
            if (const auto T=FCombatContactSampler::RefineFirstContact(WeaponAt,ClubAt,PairTravel,Settings->ContactToleranceCm))
            {
                const auto Blade=WeaponAt(*T),Club=ClubAt(*T);
                FVector BladePoint,ClubPoint;
                FMath::SegmentDistToSegmentSafe(Blade.A,Blade.B,Club.A,Club.B,BladePoint,ClubPoint);
                if (ClearToContact(M,Blade,BladePoint,*T) && ClearToContact(Other,Club,ClubPoint,*T))
                    Events.Add({*T,I,J,true,nullptr,{}});
            }
        }
    }
    for (auto& Flight:Flights)
        if (!CollectProjectile(Span,*Flight,Events,TravelCm)) return false;
    return true;
}

bool UExperimentCombatWorldComponent::CollectProjectile(const FCombatSpan& Span,AExperimentProjectile& Projectile,
    TArray<FCombatEvent>& Events,double& TravelCm)
{
    using namespace experiment;
    const auto& F=Projectile.ReadFlight();
    const double Start=F.Travelled;
    const double End=FMath::Min(F.Launch.rangeMeters,Start+Span.Seconds*Settings->ProjectileSpeedCmPerSecond/100.);
    const auto K=LatitudeTrajectory::BoundCurvature(F.Launch,Start,End);
    if (!K || F.bEnded || F.SpatialRevision!=Bindings.PlayerKey.SpatialRevision || F.ConfigRevision!=ConfigRevision)
        return false;
    const double Travel=100*(End-Start);
    const double Radius=Settings->ProjectileRadiusCm;
    const double Tolerance=Settings->ContactToleranceCm;
    TravelCm=FMath::Max(TravelCm,Travel);
    auto Distance=[&](double T){return FMath::Lerp(Start,End,T);};
    auto Sphere=[&](double T){
        const FVector Center=Projectile.SamplePath(Distance(T)).GetValue();
        return FCombatSegment{Center,Center,Radius};
    };
    for (int32 I=1;I<Members.Num();++I)
    {
        const auto& M=Members[I];
        if (M.bStory || !M.Vital->IsAlive()) continue;
        auto Body=[&](double T){return Span.Body(M,T);};
        const double Bound=Travel+Span.Travel(M);
        TravelCm=FMath::Max(TravelCm,Bound);
        if (const auto T=FCombatContactSampler::RefineFirstContact(Sphere,Body,Bound,Tolerance))
            Events.Add({*T,0,I,false,&Projectile,{Distance(*T),ImpactSurface::Body,M.Key.Entity,1}});
    }

    if (Bindings.Environment.QueryWood)
    {
        TArray<FCombatWoodHit> Hits;
        FCombatWoodQuery Query{Bindings.PlayerKey.Run,Bindings.PlayerKey.RecoveryGeneration,Step,Group+1,
            F.Action,F.Launch,Span.Seconds,Start,End,Radius,Tolerance,{}};
        if (!Span.SampleBodies(Members,Query.Bodies) || !Bindings.Environment.QueryWood(Query,Hits)) return false;
        for (const auto& Hit:Hits)
        {
            const auto& G=Hit.Geometry;
            if (!G.entity || !G.generation || !G.geometryRevision || !G.poseRevision || !Hit.Component ||
                !FMath::IsFinite(Hit.DistanceMeters) || Hit.DistanceMeters<Start || Hit.DistanceMeters>End) return false;
            const double T=End==Start ? 0. : (Hit.DistanceMeters-Start)/(End-Start);
            Events.Add({T,0,INDEX_NONE,false,&Projectile,
                {Hit.DistanceMeters,ImpactSurface::Wood,G.entity,Hit.Component}});
        }
    }

    // Refine every chord to the contact tolerance, not just the broad-phase
    // error. Query each static component separately so an air wall at a seam
    // remains eligible even if the ground also returned a blocking result.
    const double Limit=FMath::Min(Settings->ChordErrorCm,Tolerance);
    const int32 Pieces=FMath::Max(1,FMath::CeilToInt((End-Start)*FMath::Sqrt(*K*100/(8*Limit))));
    const auto Shape=FCollisionShape::MakeSphere(float(Radius));
    TArray<const UBoxComponent*> Walls;
    Spatial->GetAirWalls(Walls);
    TInlineComponentArray<UPrimitiveComponent*> Primitives;
    Spatial->GetComponents(Primitives);
    auto SweepStatic=[&](UPrimitiveComponent& Component,ImpactSurface Surface,uint64 Entity,uint64 Part,int32 Target)
    {
        for (int32 Index=0;Index<Pieces;++Index)
        {
            const double A=double(Index)/Pieces,B=double(Index+1)/Pieces;
            const auto From=Sphere(A).A,To=Sphere(B).A;
            FHitResult Hit;
            double T=A;
            if (!Component.OverlapComponent(From,FQuat::Identity,Shape))
            {
                if (From==To || !Component.SweepComponent(Hit,From,To,FQuat::Identity,Shape,true)) continue;
                T=FMath::Lerp(A,B,double(Hit.Time));
            }
            Events.Add({T,0,Target,false,&Projectile,{Distance(T),Surface,Entity,Part}});
            break;
        }
    };
    for (auto* Component:Primitives)
    {
        const int32 WallIndex=Walls.IndexOfByKey(Cast<UBoxComponent>(Component));
        if (WallIndex!=INDEX_NONE)
            SweepStatic(*Component,ImpactSurface::Boundary,MAX_uint64,uint64(WallIndex)+2,INDEX_NONE);
        else if (Component==Spatial->GetSurface())
            SweepStatic(*Component,ImpactSurface::Ground,MAX_uint64,1,INDEX_NONE);
    }
    for (int32 I=0;I<Members.Num();++I)
        if (Members[I].bStory)
            SweepStatic(*Members[I].StoryContact,ImpactSurface::Story,Members[I].Key.Entity,1,I);
    return true;
}
