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
#include <algorithm>

bool UExperimentCombatWorldComponent::ResolveGroup(const FCombatSpan& Span,TArrayView<const FCombatEvent> GroupEvents)
{
    using namespace experiment;
    if (!IsCombatReady() || GroupEvents.IsEmpty() || Group==MAX_uint64) return false;
    const auto Occurred=Hero->OrderOccurrence();
    if (!Occurred.Order) return false;
    const auto Protection=Hero->PlayerMovement()->CaptureDodgeProtection(Bindings.PlayerKey,Occurred);
    const ContactOccurrence When{Bindings.PlayerKey.Run,Step,++Group,Occurred.Seconds};
    std::vector<CombatantState> Roster;
    std::vector<ActiveAttack> Active;
    std::vector<BodyContact> Bodies;
    std::vector<BladeContact> Blades;
    for (const auto& M:Members)
    {
        if (M.bStory)
        {
            Roster.push_back({FCombatDataMapper::ToCore(M.Key),CombatRole::StoryParticipant,1,1});
            continue;
        }
        Roster.push_back(M.Vital->CaptureState().State);
        if (!M.Vital->IsAlive() || !M.Weapon.IsValid()) continue;
        const auto& W=M.Weapon->ReadWeapon();
        if (M.Weapon->Phase()==ECombatAttackPhase::Active)
            Active.push_back({W.Swing->Action,W.bClub ? CombatMove::Club : CombatMove::Sword,W.Swing->Damaged});
        if (M.Unarmed.Phase && M.Unarmed.Phase()==ECombatAttackPhase::Active)
            if (const auto Punch=M.Unarmed.Capture()) Active.push_back(*Punch);
    }
    auto Melee=[&](int32 Index)->const ActiveAttack* {
        for (const auto& A:Active) if (A.key.source==Roster[Index].key) return &A;
        return nullptr;
    };
    for (const auto& Event:GroupEvents)
    {
        if (Event.Projectile) continue;
        const auto* Attack=Melee(Event.Attacker);
        if (!Attack) continue;
        if (Event.bBlade)
        {
            if (const auto* Club=Melee(Event.Target)) Blades.push_back({Attack->key,Club->key});
        }
        else Bodies.push_back({Attack->key,Roster[Event.Target].key});
    }
    struct FTerminal { AExperimentProjectile* Projectile; ProjectileAdvance Advance; };
    TArray<FTerminal> Terminals;
    for (auto& P:Flights)
    {
        const auto& State=P->ReadFlight();
        if (State.bEnded) continue;
        std::vector<ProjectileContact> Hits;
        for (const auto& Event:GroupEvents)
            if (Event.Projectile==P.Get() && (Event.Target==INDEX_NONE || Roster[Event.Target].health>0))
                Hits.push_back(Event.Impact);
        if (Hits.empty()) continue;
        const auto First=CombatRules::FirstImpact(State.Move,State.Travelled,State.Launch.rangeMeters,
            State.Launch.rangeMeters,Settings->ContactToleranceCm/100.,Hits);
        if (!First || !First->contact) return false;
        Terminals.Add({P.Get(),*First});
        if (First->outcome==FlightOutcome::Absorbed) continue;
        Active.push_back({State.Action,State.Move,{}});
        if (First->outcome==FlightOutcome::Explode)
        {
            const auto Point=P->SamplePath(First->distanceMeters);
            if (!Point) return false;
            const auto& At=*First->contact;
            const auto* E=GroupEvents.FindByPredicate([&](const auto& Event){
                return Event.Projectile==P.Get() && Event.Impact.distanceMeters==At.distanceMeters &&
                    Event.Impact.entity==At.entity && Event.Impact.component==At.component;
            });
            if (!E) return false;
            for (int32 I=1;I<Members.Num();++I)
                if (!Members[I].bStory && FCombatContactSampler::InExplosion(Span.Body(Members[I],E->T),
                    *Point,Settings->ExplosionRadiusCm)) Bodies.push_back({State.Action,Roster[I].key});
        }
        else if (First->contact->surface==ImpactSurface::Body)
            for (const auto& Target:Roster)
                if (Target.key.entity==First->contact->entity) Bodies.push_back({State.Action,Target.key});
    }
    const CombatGroupSnapshot Snapshot{When,{When,Roster.front().key,Protection.bProtected},Roster,
        size_t(Members.Num()),Active,Bodies,Blades,Settings->ClubDamage,Settings->PunchDamage};
    const auto Plan=CombatRules::ResolveGroup(Snapshot);
    if (!Plan || !ApplyGroup(Snapshot,*Plan)) return false;
    for (auto& Terminal:Terminals)
    {
        auto& P=*Terminal.Projectile;
        if (!P.CommitAdvance(Terminal.Advance.distanceMeters) || !P.EndOnce()) return false;
    }
    return true;
}

bool UExperimentCombatWorldComponent::ApplyGroup(const experiment::CombatGroupSnapshot& Snapshot,
    const experiment::CombatPlan& Plan)
{
    if (!IsCombatReady() || Snapshot.roster.size()!=size_t(Members.Num())) return false;
    for (int32 I=0;I<Members.Num();++I)
    {
        if (Members[I].bStory) continue;
        const auto& Runtime=Members[I].Vital->CaptureState();
        if (Runtime.State.revision!=Snapshot.roster[I].revision || Runtime.State.key!=Snapshot.roster[I].key ||
            Runtime.State.revision==MAX_uint64 || Runtime.LaunchSerial==MAX_uint64) return false;
        for (const auto& Pair:Plan.parries)
            if (Pair.club.source==Runtime.State.key && !Members[I].Vital->CanReceiveLaunch()) return false;
    }
    const bool bParry=!Plan.parries.empty();
    for (const auto& Damage:Plan.damage)
        for (auto& M:Members)
        {
            if (FCombatDataMapper::ToCore(M.Key)!=Damage.hit.action.source || !M.Weapon.IsValid()) continue;
            const auto& W=M.Weapon->ReadWeapon();
            if (W.Swing && W.Swing->Action==Damage.hit.action) M.Weapon->CommitContact(Damage.hit.target);
            if (M.Unarmed.Capture)
            {
                const auto Punch=M.Unarmed.Capture();
                if (Punch && Punch->key==Damage.hit.action) M.Unarmed.CommitHit(Damage.hit.target);
            }
        }
    bool bPlayerDied=false;
    for (int32 I=0;I<Members.Num();++I)
    {
        auto& M=Members[I];
        if (M.bStory) continue;
        const auto Key=Snapshot.roster[I].key;
        double Total=0;
        for (const auto& Damage:Plan.damage)
            if (Damage.hit.target==Key)
            {
                Total+=Damage.amount;
                if (Damage.amount>0) StageAudio(M,EWorldAudioCue::Hit,M.Character->GetActorLocation());
            }
        FVector Launch=FVector::ZeroVector;
        for (const auto& Pair:Plan.parries)
            if (Pair.club.source==Key)
            {
                Launch=FCombatDataMapper::ToUEPlan(Frame,M.Character->GetActorLocation(),Hero->GetActorLocation(),
                    Settings->LaunchUpCmPerSecond,Settings->LaunchAwayCmPerSecond);
                M.Weapon->Drop(Launch*.6);
                StageAudio(M,EWorldAudioCue::Parry,M.Weapon->GetActorLocation());
            }
        const double Until=I==0 && bParry ? Snapshot.when.seconds+Settings->StaggerSeconds : 0;
        if (Total>0 || Until>0 || !Launch.IsNearlyZero()) M.Vital->ApplyPlan(Total,Until,Launch);
        if (Snapshot.roster[I].health>0 && !M.Vital->IsAlive())
            StageAudio(M,EWorldAudioCue::Defeat,M.Character->GetActorLocation());
        if (!M.Vital->IsAlive() || Until>0)
        {
            if (M.Weapon.IsValid()) M.Weapon->Runtime.Swing.Reset();
            if (M.Unarmed.Cancel) M.Unarmed.Cancel();
            if (I==0 && !M.Vital->IsAlive()) bPlayerDied=true;
        }
    }
    if (bPlayerDied) Hero->StopPlayerActions(EPlayerInterruption::Phase);
    else if (bParry) Hero->StopVoluntaryMotionForStagger();
    return true;
}
