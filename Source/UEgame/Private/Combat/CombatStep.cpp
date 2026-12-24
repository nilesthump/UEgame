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

bool FCombatSpan::SampleBodies(TConstArrayView<FCombatMember> Members,TArray<FCombatSupportSample>& Out) const
{
    Out.Reset(Members.Num());
    for (const auto& M:Members)
    {
        if (M.bStory) continue;
        if (!M.Character.IsValid() || !M.Vital.IsValid()) return false;
        if (!M.Vital->IsAlive()) continue;
        const auto* Movement=M.Character->GetCharacterMovement();
        if (!IsValid(Movement) || !Movement->IsRegistered()) return false;
        UPrimitiveComponent* Support=nullptr;
        if (Movement->IsMovingOnGround() || Movement->MovementMode==MOVE_Custom)
        {
            // An old walkable floor may now be outside standing range.
            // Only a current supporting surface can veto a change in the wood.
            FFindFloorResult Floor;
            Movement->FindFloor(M.Character->GetActorLocation(),Floor,false);
            if (Floor.IsWalkableFloor() && Floor.GetDistanceToFloor()<=UCharacterMovementComponent::MAX_FLOOR_DIST)
            {
                Support=Floor.HitResult.GetComponent();
                if (!IsValid(Support) || !Support->IsRegistered() || !Support->IsQueryCollisionEnabled() ||
                    Support->GetWorld()!=M.Character->GetWorld()) return false;
            }
        }
        Out.Add({M.Key,Body(M,0.),Body(M,1.),Support});
    }
    return true;
}

bool UExperimentCombatWorldComponent::PrepareCommonSpan(FCombatSpan& Span,TArray<FCombatEvent>& Events,double& Travel)
{
    auto& Environment=Bindings.Environment;
    const double Tolerance=Settings->ContactToleranceCm;
    for (;;)
    {
        Events.Reset();
        Travel=0;
        if (!CollectEvents(Span,Events,Travel) || !FMath::IsFinite(Travel)) return false;
        Events.Sort([](const auto& A,const auto& B){return A.T<B.T;});
        if (!Environment.PreparePrefix) return true;
        // A preview is read-only. Re-query the shorter segment if a verified
        // contact, a wood motion constraint or a weather event arrives first.
        const auto* First=Events.FindByPredicate([&](const auto& E){return E.T*Travel>Tolerance;});
        auto Shorten=[&](double Seconds){
            if (!(Seconds>0) || !(Seconds<Span.Seconds)) return false;
            const auto End=FMath::Lerp(Span.Begin,Span.End,Seconds/Span.Seconds);
            if (!(End>Span.Begin)) return false;
            Span.End=End;
            Span.Seconds=Seconds;
            return true;
        };
        if (First && (1.-First->T)*Travel>Tolerance)
        {
            if (!Shorten(First->T*Span.Seconds)) return false;
            continue;
        }
        auto& Weapon=*Members[0].Weapon;
        auto& Swing=Weapon.Runtime.Swing;
        const bool bBlade=Swing && Weapon.Phase()==ECombatAttackPhase::Active && Members[0].Vital->IsAlive();
        FCombatEnvironmentSpan Request{Bindings.PlayerKey.Run,Bindings.PlayerKey.RecoveryGeneration,Step,Group+1,
            Span.Seconds,Weapon.SampleMotion(Span.Center(Members[0],0),0),
            Weapon.SampleMotion(Span.Center(Members[0],1),Span.Seconds),bBlade ? &Swing->Cut : nullptr,{},
            bBlade && Swing->bVertical,bBlade ? Swing->Aim : FVector::ZeroVector,{}};
        if (!Span.SampleBodies(Members,Request.Bodies)) return false;
        for (const auto& P:Flights)
        {
            const auto& Flight=P->ReadFlight();
            if (Flight.Move!=experiment::CombatMove::Fireball) continue;
            std::vector<experiment::ProjectileContact> Hits;
            double Earliest=0;
            for (const auto& Event:Events)
            {
                if (Event.Projectile!=P.Get()) continue;
                if (Hits.empty()) Earliest=Event.T;
                if ((Event.T-Earliest)*Travel>Tolerance) break;
                Hits.push_back(Event.Impact);
            }
            if (Hits.empty()) continue;
            const auto Impact=experiment::CombatRules::FirstImpact(Flight.Move,Flight.Travelled,
                Flight.Launch.rangeMeters,Flight.Launch.rangeMeters,Tolerance/100.,Hits);
            if (!Impact) return false;
            if (Impact->outcome==experiment::FlightOutcome::Explode)
            {
                const auto Point=P->SamplePath(Impact->distanceMeters);
                if (!Point) return false;
                Request.Ignitions.Add({Flight.Action,Flight.Entity,*Point,Settings->ExplosionRadiusCm});
            }
        }
        if (Span.Seconds==0 && Request.Ignitions.IsEmpty()) return true;
        const auto Accepted=Environment.PreparePrefix(Request);
        if (!Accepted || *Accepted!=Span.Seconds)
        {
            Environment.AbortPrefix();
            if (Accepted && *Accepted==0. && bBlade && Span.Seconds>0.)
            {
                // No interval has been committed. Removing the active swing
                // guarantees that the same blocker cannot retry indefinitely.
                Swing.Reset();
                continue;
            }
            if (!Accepted || !Shorten(*Accepted)) return false;
            continue;
        }
        if (!Environment.CommitPrefix(Request))
        {
            Environment.AbortPrefix();
            return false;
        }
        ++Group;
        return true;
    }
}

bool UExperimentCombatWorldComponent::AdvanceSpan(FCombatSpan Span,double* Advanced)
{
    TArray<FCombatEvent> Events;
    double Travel=0;
    if (!PrepareCommonSpan(Span,Events,Travel)) return false;
    if (Advanced) *Advanced=Span.Seconds;
    const double Tolerance=Settings->ContactToleranceCm;
    for (int32 Begin=0;Begin<Events.Num();)
    {
        int32 End=Begin+1;
        while (End<Events.Num() && (Events[End].T-Events[Begin].T)*Travel<=Tolerance) ++End;
        if (!ResolveGroup(Span,{Events.GetData()+Begin,End-Begin})) return false;
        Begin=End;
    }
    if (Span.Seconds<=0)
    {
        Flights.RemoveAll([](const auto& P){
            if (!P->ReadFlight().bEnded) return false;
            P->Destroy();
            return true;
        });
        return true;
    }

    for (auto& M:Members)
    {
        if (!M.Weapon.IsValid()) continue;
        auto& W=*M.Weapon;
        if (W.ReadWeapon().bDropped)
        {
            const auto Up=(W.GetActorLocation()-FCombatDataMapper::Centimeters(Frame.centerMeters)).GetSafeNormal();
            W.AdvanceDrop(Up*GetWorld()->GetGravityZ(),Span.Seconds);
        }
        else W.CommitAdvance(Span.Center(M,1),Span.Seconds);
        if (M.Unarmed.Advance) M.Unarmed.Advance(Span.Seconds);
    }
    for (auto& P:Flights)
    {
        const auto& F=P->ReadFlight();
        if (F.bEnded) continue;
        const double End=FMath::Min(F.Launch.rangeMeters,F.Travelled+Settings->ProjectileSpeedCmPerSecond*Span.Seconds/100.);
        if (!P->CommitAdvance(End) || (End==F.Launch.rangeMeters && !P->EndOnce())) return false;
    }
    Flights.RemoveAll([](const auto& P){
        if (!P->ReadFlight().bEnded) return false;
        P->Destroy();
        return true;
    });
    return true;
}

bool UExperimentCombatWorldComponent::TickCombat(double Dt)
{
    if (!FMath::IsFinite(Dt) || Step==MAX_uint64 || !IsCombatReady()) return false;
    ++Step;
    Group=0;
    CancelStaleWindups();
    FCombatBatch Batch;
    for (auto& M:Members)
    {
        if (M.bStory) continue;
        M.Current=FCombatSegment::Body(*M.Character->GetCapsuleComponent());
        const double Health=M.Vital->CaptureState().State.health;
        if (!M.Vital->SettleLanding(*Settings)) return false;
        if (M.Vital->CaptureState().State.health<Health)
        {
            StageAudio(M,EWorldAudioCue::Hit,M.Character->GetActorLocation());
            if (!M.Vital->IsAlive()) StageAudio(M,EWorldAudioCue::Defeat,M.Character->GetActorLocation());
        }
    }

    for (double Elapsed=0;Elapsed<Dt;)
    {
        double Seconds=FMath::Min(Dt-Elapsed,Settings->MaximumSubstepSeconds);
        for (const auto& M:Members)
        {
            if (M.Weapon.IsValid() && M.Weapon->ReadWeapon().Swing)
                Seconds=FMath::Min(Seconds,M.Weapon->Remaining());
            if (M.Unarmed.Phase && M.Unarmed.Phase()!=ECombatAttackPhase::Idle)
                Seconds=FMath::Min(Seconds,M.Unarmed.PhaseRemaining());
        }
        for (const auto& P:Flights)
        {
            const auto& F=P->ReadFlight();
            const double Remaining=(F.Launch.rangeMeters-F.Travelled)*100./Settings->ProjectileSpeedCmPerSecond;
            Seconds=FMath::Min(Seconds,Remaining);
        }
        if (!(Seconds>0) || Elapsed+Seconds==Elapsed) return false;
        FCombatSpan Span{Elapsed/Dt,(Elapsed+Seconds)/Dt,Seconds};
        if (!AdvanceSpan(Span,&Seconds) || Elapsed+Seconds==Elapsed) return false;
        Elapsed+=Seconds;
    }
    for (auto& M:Members) M.Previous=M.Current;
    auto Pending=MoveTemp(Requests);
    auto Npcs=MoveTemp(NpcRequests);
    Pending.Sort([](const auto& A,const auto& B){return A.SourceOrder<B.SourceOrder;});
    Npcs.Sort([](const auto& A,const auto& B){return A.Key.Entity<B.Key.Entity;});
    for (const auto& Intent:Npcs)
    {
        const bool bAccepted=StartNpc(Intent);
        if (Bindings.Encounter.Resolved)
            Bindings.Encounter.Resolved(Intent.Key,Intent.Target,Intent.Kind,bAccepted);
        if (bAccepted && !AdvanceSpan({1,1,0})) return false;
    }
    for (const auto& Intent:Pending)
        if (StartPlayer(Intent,Batch) && !AdvanceSpan({1,1,0})) return false;

    if (!IsCombatReady()) return false;
    // The revisit has no rescue roster or Session batch cursor. Its physical
    // step still advances projectiles, cutting, weather and player actions.
    if (Bindings.bRevisit) return true;
    bool bChild=false;
    int32 Dead=0;
    for (const auto& M:Members)
    {
        if (M.bStory) continue;
        const auto& State=M.Vital->CaptureState().State;
        if (State.role==experiment::CombatRole::Child) bChild=M.Vital->IsAlive();
        if (State.role==experiment::CombatRole::Goblin && !M.Vital->IsAlive()) ++Dead;
    }
    Batch.Encounter={Bindings.PlayerKey.Run,Step,true,Members[0].Vital->IsAlive(),bChild,Dead==5,
        Bindings.PlayerKey.RecoveryGeneration};
    return Bindings.CommitBatch(Batch);
}
