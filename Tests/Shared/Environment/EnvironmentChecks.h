#pragma once

#include "experiment/Environment/EnvironmentOutcomeRules.h"
#include <array>
#include <cmath>

namespace experiment::checks {
inline bool EnvironmentContact() {
    const EnvironmentCoverage tetra{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}},
                                     {{0,1,2},{0,3,1},{0,2,3},{1,3,2}}};
    const auto volume = EnvironmentGeometry::Volume(tetra);
    if (!volume || std::abs(*volume-1.0/6.0)>1.e-12 ||
        EnvironmentGeometry::Gap({{0.1,0.1,0.1},0.1},tetra)!=-0.1) return false;
    auto open=tetra;
    open.faces.back()=open.faces.front();
    if (EnvironmentGeometry::Volume(open) || EnvironmentGeometry::Gap({{0.9,0.9,0.9},0.01},open)) return false;
    const auto corner = EnvironmentGeometry::Gap({{0.9,0.9,0.9},0.01},tetra);
    if (!corner || *corner <= 0) return false; // inside AABB but outside actual material
    const auto flames = EnvironmentGeometry::BuildFlameVolumes(tetra.points,{-10,0,0},0.5,1.0);
    if (!flames || flames->size()!=4 || flames->front().center.x!=0.25 ||
        flames->front().radius!=0.5) return false;
    // Both endpoints miss. Source moves right, target left, and the flame grows.
    const auto contact = EnvironmentGeometry::FindContactPrefix([&](double alpha) {
        auto moving = tetra;
        for (auto& p : moving.points) p.x -= 2*alpha;
        return EnvironmentGeometry::Gap({{-2+3*alpha,0.1,0.1},0.2+alpha},moving);
    },6,1.e-8);
    if (!contact || !contact->hit || std::abs(contact->alpha-0.3)>1.e-7) return false;
    const auto rotated = EnvironmentGeometry::FindContactPrefix([&](double alpha) {
        return EnvironmentGeometry::Gap({{std::cos(3.141592653589793*alpha)+0.1,
            std::sin(3.141592653589793*alpha)-1.0,0.1},0.01},tetra);
    },3.142,1.e-7);
    const auto miss = EnvironmentGeometry::FindContactPrefix([](double t) {
        return std::abs(t-0.5)+0.01;
    },2,1.e-8);
    return rotated && rotated->hit && rotated->alpha>0.4 && rotated->alpha<0.5 && miss && !miss->hit &&
        !EnvironmentGeometry::FindContactPrefix([](double) { return std::optional<double>{}; },1,1.e-6);
}

inline bool EnvironmentRainAndDrying() {
    EnvironmentClock clock{179.99};
    const EnvironmentPolicy policy;
    std::array<EnvironmentFuel,3> fuel{{
        {{1,1},FuelKind::Grass,500,500,1},
        {{2,1},FuelKind::Stump,500,500,1},
        {{3,1},FuelKind::Wood,500,500,1}
    }};
    const auto ignite = [&](unsigned i, IgnitionSource source) {
        std::array<EnvironmentIgnition,2> input{{{fuel[i].id,source},{fuel[i].id,source}}};
        return EnvironmentRules::EvaluateIgnitions(clock,policy,fuel,input);
    };
    if (ignite(0,IgnitionSource::Fireball)!=1 ||
        EnvironmentRules::NextBoundary(clock,policy,fuel,181)!=180 ||
        !EnvironmentRules::Integrate(clock,policy,fuel,180) || clock.rainEvents!=1 ||
        fuel[0].intensity<=0 || fuel[0].wetness!=1 || ignite(1,IgnitionSource::Fireball)!=0 ||
        ignite(1,IgnitionSource::Flame)!=1) return false;
    const auto frozen = fuel;
    const std::array<EnvironmentIgnition,2> stale{{{{3,1},IgnitionSource::Flame},{{7,9},IgnitionSource::Flame}}};
    if (EnvironmentRules::EvaluateIgnitions(clock,policy,fuel,stale) || frozen!=fuel) return false;
    auto divided = fuel;
    auto cursor = clock;
    for (int t=181;t<300;++t) if (!EnvironmentRules::Integrate(cursor,policy,divided,t)) return false;
    if (!EnvironmentRules::Integrate(clock,policy,fuel,299) ||
        std::abs(fuel[0].intensity-divided[0].intensity)>1.e-10 ||
        std::abs(fuel[0].remaining-divided[0].remaining)>1.e-10 ||
        ignite(2,IgnitionSource::Flame)!=1 || fuel[2].intensity>1.0/120.0 ||
        ignite(2,IgnitionSource::Flame)!=0 ||
        !EnvironmentRules::Integrate(clock,policy,fuel,300) || fuel[2].intensity!=0 ||
        ignite(0,IgnitionSource::Flame)!=0 || ignite(1,IgnitionSource::Fireball)!=0 ||
        !EnvironmentRules::Integrate(clock,policy,fuel,329.99) || ignite(2,IgnitionSource::Fireball)!=0 ||
        !EnvironmentRules::Integrate(clock,policy,fuel,330) || fuel[2].intensity!=0 ||
        ignite(2,IgnitionSource::Fireball)!=1 || EnvironmentRules::CanSealOldEra(clock,{},fuel)) return false;
    const auto rekindled = fuel[2];
    if (!EnvironmentRules::Integrate(clock,policy,fuel,330.25) || clock.rainEvents!=2 ||
        fuel[2].wetness!=0 || fuel[2].intensity<rekindled.intensity ||
        std::abs(fuel[2].remaining-(rekindled.remaining-.25*rekindled.rate))>1.e-9 ||
        EnvironmentRules::CanSealOldEra(clock,{330},fuel)) return false;
    return EnvironmentRules::Integrate(clock,policy,fuel,840) && fuel[2].remaining==0 &&
        ignite(2,IgnitionSource::Fireball)==0 && EnvironmentRules::CanSealOldEra(clock,{330},fuel);
}

inline bool EnvironmentMaterialTransfer() {
    const EnvironmentFuel stump{{15,1},FuelKind::Wood,100,60,2,0.3,1,0.4,IgnitionSource::Flame};
    const std::array<RetainedCoverage,2> pieces{{{{15,2},1},{{15,3},2}}};
    const auto cut = EnvironmentGeometry::PartitionCoverage(stump,4,pieces);
    if (!cut || cut->retained.size()!=2 || cut->removedRemaining!=15 ||
        cut->retained[0].remaining!=15 || cut->retained[1].remaining!=30 ||
        cut->retained[1].rate!=1 || cut->retained[0].intensity!=0.3 ||
        cut->retained[1].wetness!=1 || cut->retained[0].charred!=0.4) return false;
    // Burn already consumed 40; a smaller residual geometry alone cannot spend it twice.
    const auto burn = EnvironmentGeometry::PartitionCoverage(stump,3,pieces);
    const auto consumed=EnvironmentGeometry::PartitionCoverage(stump,0,{});
    if (!consumed || consumed->removedRemaining!=60 || !consumed->retained.empty()) return false;
    auto duplicate = pieces;
    duplicate[0].target=pieces[1].target;
    return burn && burn->removedRemaining==0 && burn->retained[0].remaining+burn->retained[1].remaining==60 &&
        !EnvironmentGeometry::PartitionCoverage(stump,2,pieces) &&
        !EnvironmentGeometry::PartitionCoverage(stump,4,duplicate);
}

inline bool EnvironmentEpochOutcome() {
    EnvironmentOutcome snapshot;
    snapshot.key={1,3,1,50,4};
    snapshot.spatialRevision=7;
    snapshot.materials={{{1,2},FuelKind::Log,1,0,1,0,1,1},
                        {{2,3},FuelKind::Stump,10,5,1,0,1,0.5}};
    snapshot.blocked={{1,2}};
    const EnvironmentSealing early{20};
    const EnvironmentPolicy policy;
    if (!EnvironmentRules::Integrate(snapshot.clock,policy,snapshot.materials,20) ||
        EnvironmentRules::CanSealOldEra(snapshot.clock,early,snapshot.materials) ||
        EnvironmentRules::NextBoundary(snapshot.clock,policy,snapshot.materials,300,false)!=180 ||
        !EnvironmentRules::Integrate(snapshot.clock,policy,snapshot.materials,300) ||
        !EnvironmentRules::CanSealOldEra(snapshot.clock,early,snapshot.materials) ||
        EnvironmentRules::CanSealOldEra(snapshot.clock,{20,true},snapshot.materials) ||
        EnvironmentRules::CanSealOldEra(snapshot.clock,{20,false,true},snapshot.materials) ||
        EnvironmentRules::CanSealOldEra(snapshot.clock,{20,false,false,true},snapshot.materials)) return false;
    if (!EnvironmentOutcomeRules::RecordDamage(snapshot.history,{{10,9},7,{4.1,5.2,0},1,2,0.4},1) ||
        !EnvironmentOutcomeRules::RecordDamage(snapshot.history,{{10,9},7,{4.2,5.2,0},2,3,0.7},1) ||
        snapshot.history.size()!=1 || snapshot.history[0].first!=1 || snapshot.history[0].last!=3) return false;
    auto wrong = snapshot.key;
    ++wrong.token;
    if (EnvironmentOutcomeRules::BuildRevisitPlan(snapshot,wrong,4,1)) return false;
    const auto plan = EnvironmentOutcomeRules::BuildRevisitPlan(snapshot,snapshot.key,4,1);
    return plan && plan->clock.schedule==RainSchedule::None && plan->retired.size()==1 &&
        plan->preserved.size()==1 && plan->preserved[0].remaining==5 && plan->preserved[0].wetness==0 &&
        snapshot.materials[1].wetness==1 && plan->growth.size()==1 && plan->growth[0].deadwood &&
        plan->growth[0].rootLocalMeters.x==4.1 && plan->growth[0].shootFuel==4;
}
}
