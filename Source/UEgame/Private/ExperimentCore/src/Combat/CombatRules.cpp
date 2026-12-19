#include "experiment/Combat/CombatRules.h"
#include <algorithm>
#include <cmath>
#include <tuple>

namespace experiment {
namespace {
bool Positive(double v) { return std::isfinite(v) && v>0; }
bool IsProjectile(CombatMove move) { return move==CombatMove::Fireball || move==CombatMove::Rock; }
auto HitKey(const BodyContact& hit) { return std::tie(hit.action,hit.target); }
auto PairKey(const BladeContact& pair) { return std::tie(pair.sword,pair.club); }
}

std::optional<ActionKind> CombatRules::PlayerMethod(CombatMove move) noexcept {
    if (move==CombatMove::Sword) return ActionKind::Sword;
    if (IsProjectile(move)) return ActionKind::Magic;
    return {};
}

std::optional<CombatPlan> CombatRules::ResolveGroup(const CombatGroupSnapshot& s) {
    if (!s.when.run || !s.when.step || !s.when.order || !std::isfinite(s.when.seconds) || s.when.seconds<0 ||
        s.when!=s.protection.when || s.requiredCount!=s.roster.size() ||
        !Positive(s.clubDamage) || !Positive(s.punchDamage)) return {};
    bool foundPlayer=false;
    for (auto it=s.roster.begin(); it!=s.roster.end(); ++it) {
        if (!it->key.entity || !it->key.generation || it->key.run!=s.when.run || !it->revision ||
            !std::isfinite(it->health) || it->health<0 ||
            std::any_of(s.roster.begin(),it,[&](const auto& v){return v.key.entity==it->key.entity;})) return {};
        switch (it->role) {
        case CombatRole::Player:
            if (foundPlayer || it->key!=s.protection.player) return {};
            foundPlayer=true;
            break;
        case CombatRole::Child: case CombatRole::Goblin: case CombatRole::StoryParticipant: break;
        default: return {};
        }
    }
    if (!foundPlayer) return {};
    const auto findActor=[&](CombatEntityKey k) -> const CombatantState* {
        for (const auto& a:s.roster) if (a.key==k) return &a;
        return nullptr;
    };
    for (auto it=s.active.begin(); it!=s.active.end(); ++it) {
        const auto& a=*it;
        const auto* source=findActor(a.key.source);
        if (!a.key.serial || !source ||
            (PlayerMethod(a.move) ? source->role!=CombatRole::Player :
                (source->role!=CombatRole::Goblin || (a.move!=CombatMove::Club && a.move!=CombatMove::Punch))) ||
            (!IsProjectile(a.move) && source->health==0) ||
            std::any_of(s.active.begin(),it,[&](const auto& b){
                return a.key==b.key || (a.key.source==b.key.source && !IsProjectile(a.move) && !IsProjectile(b.move));
            })) return {};
        if (IsProjectile(a.move) && !a.damaged.empty()) return {};
        for (const auto& target:a.damaged) if (!findActor(target)) return {};
    }
    const auto findAction=[&](CombatActionKey k) -> const ActiveAttack* {
        for (const auto& a:s.active) if (a.key==k) return &a;
        return nullptr;
    };
    CombatPlan plan;
    // Freeze the whole set of blade pairs before evaluating any bodies. Only
    // the matched sword/body and the parried club lose their damage.
    for (const auto& pair:s.blades) {
        const auto* sword=findAction(pair.sword);
        const auto* club=findAction(pair.club);
        if (!sword || !club || sword->move!=CombatMove::Sword || club->move!=CombatMove::Club) return {};
        plan.parries.push_back(pair);
    }
    std::sort(plan.parries.begin(),plan.parries.end(),[](const auto& a,const auto& b){return PairKey(a)<PairKey(b);});
    plan.parries.erase(std::unique(plan.parries.begin(),plan.parries.end(),
        [](const auto& a,const auto& b){return PairKey(a)==PairKey(b);}),plan.parries.end());
    for (auto it=s.bodies.begin(); it!=s.bodies.end(); ++it) {
        const auto& hit=*it;
        const auto* attack=findAction(hit.action);
        const auto* target=findActor(hit.target);
        if (!attack || !target) return {};
        if (attack->move==CombatMove::Rock && std::any_of(s.bodies.begin(),it,[&](const auto& old){
            return hit.action==old.action && hit.target!=old.target;
        })) return {};
        if (target->health==0 || target->role==CombatRole::StoryParticipant ||
            hit.target==hit.action.source || (target->role==CombatRole::Player && s.protection.protectedNow) ||
            std::find(attack->damaged.begin(),attack->damaged.end(),hit.target)!=attack->damaged.end() ||
            std::any_of(plan.parries.begin(),plan.parries.end(),[&](const auto& p){
                return p.club==hit.action || (p.sword==hit.action && p.club.source==hit.target);
            })) continue;
        double amount=target->health;
        if (!PlayerMethod(attack->move)) {
            if (target->role==CombatRole::Goblin) continue;
            amount=std::min(amount,attack->move==CombatMove::Club ? s.clubDamage : s.punchDamage);
        }
        plan.damage.push_back({hit,amount});
    }
    std::sort(plan.damage.begin(),plan.damage.end(),
        [](const auto& a,const auto& b){return HitKey(a.hit)<HitKey(b.hit);});
    plan.damage.erase(std::unique(plan.damage.begin(),plan.damage.end(),
        [](const auto& a,const auto& b){return HitKey(a.hit)==HitKey(b.hit);}),plan.damage.end());
    return plan;
}

std::optional<double> CombatRules::EvaluateLanding(const LandingSnapshot& s) noexcept {
    const auto v=s.incomingMetersPerSecond;
    const auto up=s.up;
    if (!s.launchSerial || s.launchSerial!=s.activeSerial || s.consumedSerial>=s.activeSerial ||
        !std::isfinite(s.safeSpeed) || s.safeSpeed<0 || !Positive(s.damagePerExcessSpeed) ||
        !(std::abs(std::hypot(up.x,up.y,up.z)-1.)<=1e-8)) return {};
    const double speed=-(v.x*up.x+v.y*up.y+v.z*up.z);
    if (!std::isfinite(speed) || speed<0) return {};
    const double damage=std::max(0.,speed-s.safeSpeed)*s.damagePerExcessSpeed;
    if (!std::isfinite(damage)) return {};
    return damage;
}

std::optional<ProjectileAdvance> CombatRules::FirstImpact(CombatMove move,double travelled,double end,
        double range,double tolerance,std::span<const ProjectileContact> contacts) noexcept {
    if (!IsProjectile(move) || !Positive(range) || !std::isfinite(travelled) || !std::isfinite(end) ||
        travelled<0 || end<travelled || end>range || !std::isfinite(tolerance) || tolerance<0) return {};
    double earliest=end;
    for (const auto& c:contacts) {
        if (!c.entity || !c.component || !std::isfinite(c.distanceMeters) || c.distanceMeters<travelled ||
            c.distanceMeters>end || c.surface<ImpactSurface::Boundary || c.surface>ImpactSurface::Wood) return {};
        earliest=std::min(earliest,c.distanceMeters);
    }
    const auto priority=[](const auto& c) {
        return std::tuple{c.surface!=ImpactSurface::Boundary,c.entity,c.component,c.surface,c.distanceMeters};
    };
    const ProjectileContact* first=nullptr;
    for (const auto& c:contacts) {
        // Anchor the group at the exact minimum, avoiding transitive epsilon ties.
        if (c.distanceMeters-earliest<=tolerance && (!first || priority(c)<priority(*first))) first=&c;
    }
    if (!first) return ProjectileAdvance{end==range ? FlightOutcome::Expire : FlightOutcome::Advance,end,{}};
    const auto outcome=first->surface==ImpactSurface::Boundary ? FlightOutcome::Absorbed :
        (move==CombatMove::Fireball ? FlightOutcome::Explode : FlightOutcome::PhysicalImpact);
    return ProjectileAdvance{outcome,first->distanceMeters,*first};
}
}
