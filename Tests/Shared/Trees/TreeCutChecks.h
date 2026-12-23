#pragma once
#include "experiment/Trees/TreeCutRules.h"
#include <array>
#include <cmath>
#include <limits>

namespace experiment::checks {
namespace tree_case {
inline TreePolygon square() { return {{-.5,-.5,0},{.5,-.5,0},{.5,.5,0},{-.5,.5,0}}; }
inline TreeMaterial stock() { return *TreeCutGeometry::Prism(21,square(),0.,2.); }
inline TreeCutRequest stroke(double start,double end,std::uint64_t id=1,double z=1.) {
    TreeCutRequest request;
    request.freshId=id;
    request.minimumBridgeArea=.0001;
    request.limit=1.;
    request.stroke={{{{0.,0.,1.},z+.04},{{0.,0.,-1.},.04-z},
                     {{0.,1.,0.},.6},{{0.,-1.,0.},.6}},
                    {1.,0.,0.},start,end,.03,false};
    return request;
}
inline bool close(double a,double b) { return std::abs(a-b)<1e-8; }
}

inline bool TreeCutProjection() {
    using namespace tree_case;
    const auto source=stock();
    for (const double ratio:{.799,.8,.801}) {
        const auto plan=TreeCutRules::Plan(source,stroke(-.5,ratio-.5));
        if (plan.decision!=(ratio>.8 ? TreeCutDecision::Severed : TreeCutDecision::Carved)) return false;
    }
    // Disjoint in Z, overlapping in projection: .5 + .5 - .3 = .7.
    const auto left=TreeCutGeometry::Prism(22,{{-.5,-.5,0},{0,-.5,0},{0,.5,0},{-.5,.5,0}},0.,.5);
    const auto right=TreeCutGeometry::Prism(22,{{-.3,-.5,0},{.2,-.5,0},{.2,.5,0},{-.3,.5,0}},1.,2.);
    if (!left || !right) return false;
    const std::array<TreeCell,2> both{left->solid[0],right->solid[0]};
    const auto result=TreeCutGeometry::Projection(source.outline,both);
    if (!result || result->exceeds || !close(result->removed,.7) || !close(result->section,1.)) return false;
    auto slanted=stroke(-.5,.1);
    slanted.stroke.sides[0].normal.x=.2;
    slanted.stroke.sides[1].normal.x=-.2;
    auto carved=TreeCutRules::Plan(source,slanted);
    if (carved.decision!=TreeCutDecision::Carved) return false;
    const auto projected=TreeCutGeometry::Projection(source.outline,carved.result[0].cuts[0].removed);
    if (!projected || !close(projected->removed,.6)) return false;
    auto malformed=both;
    malformed[0].faces.pop_back();
    return !TreeCutGeometry::Projection(source.outline,malformed);
}

inline bool TreeCutBudget() {
    using namespace tree_case;
    const auto source=stock();
    auto blade=stroke(-.6,.3);
    blade.limit=.2;
    auto first=TreeCutRules::Plan(source,blade);
    if (first.decision!=TreeCutDecision::Blocked || !close(first.fraction,1./3.) || !first.charged.empty())
        return false;
    blade.stroke.end=-.3;
    first=TreeCutRules::Plan(source,blade);
    if (first.decision!=TreeCutDecision::Carved || first.charged.size()!=1 ||
        !close(first.charged[0].used,.2) || first.charged[0].cut!=1) return false;
    const auto& wood=first.result[0];
    auto repeat=stroke(-.3,-.1,2);
    repeat.limit=.2;
    repeat.prior=first.charged;
    const auto stop=TreeCutRules::Plan(wood,repeat);
    if (stop.decision!=TreeCutDecision::Blocked || !close(stop.fraction,0.) || !stop.result.empty()) return false;
    repeat.prior={};
    repeat.stroke.begin=-.6;
    auto second=TreeCutRules::Plan(wood,repeat);
    if (second.decision!=TreeCutDecision::Carved || second.result[0].cuts.size()!=1 ||
        second.charged.size()!=1 || second.charged[0].cut!=1 || !close(second.charged[0].used,.2)) return false;
    auto other=TreeCutRules::Plan(second.result[0],stroke(-.6,.1,3,1.6));
    if (other.decision!=TreeCutDecision::Carved || other.result[0].cuts.size()!=2 ||
        other.charged[0].cut!=3) return false;
    auto empty=TreeCutRules::Plan(other.result[0],stroke(-.6,-.11,4));
    if (empty.decision!=TreeCutDecision::Clear || !empty.charged.empty()) return false;
    // The lower opening is encountered first but the upper one runs out first.
    const auto lower=TreeCutRules::Plan(source,stroke(-.5,-.3,5,.96));
    if (lower.decision!=TreeCutDecision::Carved) return false;
    const auto upper=TreeCutRules::Plan(lower.result[0],stroke(-.5,-.25,6,1.04));
    if (upper.decision!=TreeCutDecision::Carved || upper.result[0].cuts.size()!=2) return false;
    auto common=stroke(-.5,.5,7);
    common.stroke.sides[0].limit=1.08;
    common.stroke.sides[1].limit=-.92;
    const std::array<TreeAllowance,2> used{{{5,.5},{6,.95}}};
    common.prior=used;
    const auto earliest=TreeCutRules::Plan(upper.result[0],common);
    if (earliest.decision!=TreeCutDecision::Blocked || !close(earliest.fraction,.3)) return false;
    auto supported=stroke(-.6,.2,4);
    supported.supported=true;
    if (TreeCutRules::Plan(other.result[0],supported).decision!=TreeCutDecision::Blocked) return false;
    supported.stroke.end=std::numeric_limits<double>::quiet_NaN();
    return TreeCutRules::Plan(other.result[0],supported).decision==TreeCutDecision::Unresolved;
}

inline bool TreeCutConnection() {
    using namespace tree_case;
    const auto source=stock();
    auto duplicate=source;
    duplicate.solid=TreeCutGeometry::Prism(21,square(),0.,1.)->solid;
    duplicate.cuts.push_back({1,.5,duplicate.solid});
    if (TreeCutGeometry::ValidateMaterial(duplicate,.0001)) return false;
    const auto first=TreeCutRules::Plan(source,stroke(-.5,-.05));
    if (first.decision!=TreeCutDecision::Carved) return false;
    auto crossing=stroke(-.5,.05,2);
    crossing.stroke.travel={-1.,0.,0.};
    const auto block=TreeCutRules::Plan(first.result[0],crossing);
    if (block.decision!=TreeCutDecision::Blocked || !block.result.empty() || !block.charged.empty()) return false;
    crossing.stroke.end=.03;
    auto limited=TreeCutRules::Plan(first.result[0],crossing);
    if (limited.decision!=TreeCutDecision::Carved || limited.result[0].cuts.size()!=2) return false;
    const auto before=TreeCutRules::Plan(source,stroke(-.5,.25));
    if (before.decision!=TreeCutDecision::Carved) return false;
    const auto thin=TreeCutRules::Thin(before.result[0],.6,.0001,false);
    const auto held=TreeCutRules::Thin(before.result[0],.6,.0001,true);
    const auto clamped=TreeCutRules::Thin(before.result[0],.1,.0001,false);
    if (!thin || !held || !clamped || thin->kind!=TimberKind::Standing || held->outline!=source.outline ||
        clamped->outline[1].x<=.25 || !TreeCutGeometry::ValidateMaterial(*clamped,.0001)) return false;
    auto ratio=TreeCutGeometry::Projection(thin->outline,thin->cuts[0].removed);
    if (!ratio || !ratio->exceeds || !close(ratio->section,.36)) return false;
    return TreeCutRules::Plan(*thin,stroke(.25,.255,2)).decision==TreeCutDecision::Severed;
}

inline bool TreeCutLineage() {
    using namespace tree_case;
    auto source=stock();
    const auto old=TreeCutRules::Plan(source,stroke(-.5,.05,14,1.7));
    if (old.decision!=TreeCutDecision::Carved) return false;
    const auto split=TreeCutRules::Plan(old.result[0],stroke(-.5,.32,15));
    if (split.decision!=TreeCutDecision::Severed || split.result.size()!=2 || split.breakCut!=15) return false;
    const auto& stump=split.result[0];
    const auto& log=split.result[1];
    if (stump.kind!=TimberKind::Stump || log.kind!=TimberKind::Log ||
        !close(stump.top,1.) || stump.top!=log.base || log.lineage!=stump.lineage ||
        stump.cuts.size()!=1 || log.cuts.size()!=2 || log.cuts[0].id!=14) return false;
    auto more=stroke(.05,.35,16,1.7);
    if (TreeCutRules::Plan(log,more).decision!=TreeCutDecision::Blocked) return false;
    more.stroke.vertical=true;
    const auto final=TreeCutRules::Plan(log,more);
    const auto along=TreeCutRules::FallDirection({1.,0.,3.},{0.,1.,0.},{0.,0.,1.});
    const auto vertical=TreeCutRules::FallDirection({0.,0.,-1.},{0.,1.,0.},{0.,0.,1.});
    return final.decision==TreeCutDecision::Severed && final.breakCut==14 &&
        final.result[0].kind==TimberKind::Log && final.result[1].kind==TimberKind::Log &&
        final.result[0].lineage==21 && final.result[1].lineage==21 &&
        along==Vec3d{1.,0.,0.} && vertical==Vec3d{0.,1.,0.};
}
}
