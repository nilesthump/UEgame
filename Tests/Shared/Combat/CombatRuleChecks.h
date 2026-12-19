#pragma once
#include "experiment/Combat/CombatRules.h"
#include <algorithm>
#include <array>
#include <limits>

namespace experiment::checks {
namespace combat_checks {
inline constexpr CombatEntityKey Player{1,1,1}, Child{1,2,1}, Left{1,3,1}, Right{1,4,1}, Teacher{1,5,1};
inline constexpr CombatActionKey Sword{Player,1}, Club{Left,1}, SecondClub{Right,1}, Fire{Player,2}, Rock{Player,3};
inline constexpr ContactOccurrence When{1,7,1,1.5};
inline constexpr CombatantState Roster[]{
    {Player,CombatRole::Player,1,100},{Child,CombatRole::Child,1,70},
    {Left,CombatRole::Goblin,1,80},{Right,CombatRole::Goblin,1,60},{Teacher,CombatRole::StoryParticipant,1,1}};
}

inline bool ContactGroup() {
    using namespace combat_checks;
    ActiveAttack attacks[]{{Sword,CombatMove::Sword,{}},{Club,CombatMove::Club,{}},{SecondClub,CombatMove::Club,{}}};
    BodyContact bodies[]{{Sword,Left},{Club,Player},{Sword,Right},{SecondClub,Player},{SecondClub,Player},
        {SecondClub,Left},{Sword,Teacher}};
    const BladeContact blades[]{{Sword,Club},{Sword,Club}};
    CombatGroupSnapshot group{When,{When,Player,false},Roster,5,attacks,bodies,blades,20,10};
    auto valid=[&]() {
        const auto plan=CombatRules::ResolveGroup(group);
        return plan && plan->parries.size()==1 && plan->parries[0].club==Club &&
            plan->damage.size()==2 && plan->damage[0].hit.action==Sword && plan->damage[0].hit.target==Right &&
            plan->damage[0].amount==60 && plan->damage[1].hit.action==SecondClub &&
            plan->damage[1].hit.target==Player && plan->damage[1].amount==20;
    };
    if (!valid()) return false;
    std::reverse(std::begin(bodies),std::end(bodies));
    if (!valid()) return false;
    group.protection.protectedNow=true;
    const auto dodge=CombatRules::ResolveGroup(group);
    if (!dodge || dodge->parries.size()!=1 || dodge->damage.size()!=1 || dodge->damage[0].hit.target!=Right) return false;
    group.blades={};
    const BodyContact later[]{{Club,Player}};
    group.bodies=later;
    const auto early=CombatRules::ResolveGroup(group);
    if (!early || !early->damage.empty()) return false;
    group.when.order++;
    group.protection.protectedNow=false;
    if (CombatRules::ResolveGroup(group)) return false;
    group.protection.when=group.when;
    const auto fresh=CombatRules::ResolveGroup(group);
    if (!fresh || fresh->damage.size()!=1 || fresh->damage[0].amount!=20) return false;
    const CombatEntityKey damaged[]{Player};
    attacks[1].damaged=damaged;
    group.protection.when.order=++group.when.order;
    const auto repeated=CombatRules::ResolveGroup(group);
    if (!repeated || !repeated->damage.empty()) return false;
    group.blades=blades;
    const auto parry=CombatRules::ResolveGroup(group);
    if (!parry || parry->parries.size()!=1 || !parry->damage.empty() || fresh->damage[0].amount!=20) return false;
    attacks[1].move=CombatMove::Punch;
    if (CombatRules::ResolveGroup(group)) return false;
    group.blades={};
    group.requiredCount++;
    if (CombatRules::ResolveGroup(group)) return false;
    group.requiredCount--;
    attacks[1].key.source.generation++;
    return !CombatRules::ResolveGroup(group);
}

inline bool DamageAndLanding() {
    using namespace combat_checks;
    if (CombatRules::PlayerMethod(CombatMove::Sword)!=ActionKind::Sword ||
        CombatRules::PlayerMethod(CombatMove::Fireball)!=ActionKind::Magic ||
        CombatRules::PlayerMethod(CombatMove::Rock)!=ActionKind::Magic ||
        CombatRules::PlayerMethod(CombatMove::Club) || CombatRules::PlayerMethod(CombatMove::Punch)) return false;
    ActiveAttack attacks[]{{Fire,CombatMove::Fireball,{}},{Rock,CombatMove::Rock,{}},{Club,CombatMove::Punch,{}}};
    const BodyContact bodies[]{{Fire,Left},{Fire,Player},{Fire,Child},{Fire,Left},{Rock,Right},{Club,Child},{Fire,Teacher}};
    CombatGroupSnapshot group{When,{When,Player,false},Roster,5,attacks,bodies,{},20,10};
    const auto plan=CombatRules::ResolveGroup(group);
    if (!plan || !plan->parries.empty() || plan->damage.size()!=4 || plan->damage[0].amount!=70 ||
        plan->damage[1].amount!=80 || plan->damage[2].amount!=60 || plan->damage[3].amount!=10) return false;
    const BodyContact piercing[]{{Rock,Child},{Rock,Left}};
    group.bodies=piercing;
    if (CombatRules::ResolveGroup(group)) return false;
    LandingSnapshot landing{2,2,1,{-7,0,30},{1,0,0},3,5};
    if (CombatRules::EvaluateLanding(landing)!=20) return false;
    landing.incomingMetersPerSecond.x=-2;
    if (CombatRules::EvaluateLanding(landing)!=0) return false;
    landing.consumedSerial=2;
    if (CombatRules::EvaluateLanding(landing)) return false;
    landing.consumedSerial=1;
    landing.launchSerial=1;
    if (CombatRules::EvaluateLanding(landing)) return false;
    landing.launchSerial=2;
    landing.incomingMetersPerSecond.y=std::numeric_limits<double>::infinity();
    return !CombatRules::EvaluateLanding(landing);
}

inline bool ProjectileOrder() {
    using enum ImpactSurface;
    using enum FlightOutcome;
    const auto fire=[](std::span<const ProjectileContact> hits,double end=10.) {
        return CombatRules::FirstImpact(CombatMove::Fireball,0,end,10,.01,hits);
    };
    ProjectileContact hits[]{{5,Body,5,2},{5.009,Wood,4,1},{5.017,Boundary,3,1}};
    auto result=fire(hits);
    if (!result || result->outcome!=Explode || !result->contact || result->contact->entity!=4) return false;
    hits[2].distanceMeters=5.009;
    std::reverse(std::begin(hits),std::end(hits));
    result=fire(hits);
    if (!result || result->outcome!=Absorbed) return false;
    const ProjectileContact immediate[]{{0,Story,2,1}};
    result=CombatRules::FirstImpact(CombatMove::Rock,0,0,10,.01,immediate);
    if (!result || result->outcome!=PhysicalImpact || result->distanceMeters!=0) return false;
    const ProjectileContact last[]{{10,Ground,2,1}};
    result=fire(last);
    if (!result || result->outcome!=Explode || result->distanceMeters!=10) return false;
    result=fire({});
    if (!result || result->outcome!=Expire || result->contact) return false;
    result=fire({},9);
    return result && result->outcome==Advance && !fire(last,9) && !fire({},10.1) &&
        !CombatRules::FirstImpact(CombatMove::Punch,0,1,10,.01,{});
}
}
