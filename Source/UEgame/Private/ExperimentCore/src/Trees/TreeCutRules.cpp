#include "experiment/Trees/TreeCutRules.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace experiment {
namespace {
using G=TreeCutGeometry;
constexpr double minStep=1.e-8;
double scalar(Vec3d a, Vec3d b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec3d scaled(Vec3d a,double v) { return {a.x*v,a.y*v,a.z*v}; }
Vec3d minus(Vec3d a,Vec3d b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
double norm(Vec3d a) { return std::sqrt(scalar(a,a)); }
struct Extent {
    double low{std::numeric_limits<double>::infinity()}, high{-std::numeric_limits<double>::infinity()};
    void include(double x) { low=std::min(low,x); high=std::max(high,x); }
};
Extent extent(const TreeCell& cell,Vec3d axis) {
    Extent bounds;
    for (const auto& face:cell.faces)
        for (const auto p:face) bounds.include(scalar(p,axis));
    return bounds;
}

void trim(std::vector<TreeCell>& cells,std::span<const TreePlane> planes) {
    std::vector<TreeCell> result;
    for (const auto& cell:cells)
        if (auto part=G::Intersect(cell,planes)) result.push_back(std::move(*part));
    cells=std::move(result);
}

TreeMaterial retained(TreeMaterial wood, std::span<const TreePlane> planes) {
    trim(wood.solid,planes);
    for (auto& cut:wood.cuts) trim(cut.removed,planes);
    std::erase_if(wood.cuts,[](const auto& cut){return cut.removed.empty();});
    return wood;
}

std::vector<TreeMaterial> split(const TreeMaterial& wood, double z, double minimum) {
    if (!(wood.base+minStep<z && z<wood.top-minStep)) return {};
    const std::array<TreePlane,1> below{{{{0,0,1},z}}}, above{{{{0,0,-1},-z}}};
    auto left=retained(wood,below), right=retained(wood,above);
    left.kind=wood.kind==TimberKind::Standing ? TimberKind::Stump : TimberKind::Log;
    left.top=right.base=z;
    right.kind=TimberKind::Log;
    if (!G::ValidateMaterial(left,minimum) || !G::ValidateMaterial(right,minimum)) return {};
    return {std::move(left),std::move(right)};
}

std::vector<TreePlane> blade(const TreeStroke& stroke,double begin,double end) {
    auto planes=stroke.sides;
    planes.push_back({scaled(stroke.travel,-1.),-begin});
    planes.push_back({stroke.travel,end});
    return planes;
}

struct Front {
    TreeCell removed;
    Extent depth;
    std::uint64_t cut{};
};

// Identify an opening by the actual material-space strip traversed by this
// contact. Merely sharing a Z interval or a projected cross-section is not enough.
std::uint64_t findOpening(const TreeMaterial& wood,const TreeCutRequest& q,const Front& front) {
    const auto& stroke=q.stroke;
    auto trace=blade(stroke,stroke.begin-stroke.trailing,front.depth.low);
    // Limit the trace to the same lateral footprint as the removed part.
    for (const auto& side:G::Planes(front.removed))
        if (std::abs(scalar(side.normal,stroke.travel))<1.e-9) trace.push_back(side);
    double best=-std::numeric_limits<double>::infinity();
    auto id=q.freshId;
    for (const auto& cut:wood.cuts) {
        // A clipped opening still owns the contact and its swing allowance on either child.
        for (const auto& gap:cut.removed) {
            auto overlap=G::Intersect(gap,trace);
            if (!overlap) continue;
            const double last=extent(*overlap,stroke.travel).high;
            if (last<front.depth.low-minStep) continue;
            if (last>best || (last==best && cut.id<id)) {
                id=cut.id;
                best=last;
            }
        }
    }
    return id;
}

double prior(const TreeCutRequest& q,std::uint64_t id) {
    for (const auto& entry:q.prior)
        if (entry.cut==id) return entry.used;
    return 0;
}
TreeCutPlan blocked(const TreeStroke& stroke,double depth) {
    TreeCutPlan result;
    result.decision=TreeCutDecision::Blocked;
    result.fraction=std::clamp((depth-stroke.begin)/(stroke.end-stroke.begin),0.,1.);
    return result;
}
bool valid(const TreeMaterial& wood,const TreeCutRequest& q) {
    const auto& s=q.stroke;
    if (!std::isfinite(s.begin) || !std::isfinite(s.end) || s.end-s.begin<minStep ||
        !std::isfinite(s.trailing) || s.trailing<=0 || !std::isfinite(norm(s.travel)) ||
        std::abs(norm(s.travel)-1.)>1.e-8 || !q.freshId || !std::isfinite(q.limit) || q.limit<=0 ||
        !G::ValidateMaterial(wood,q.minimumBridgeArea) ||
        std::any_of(wood.cuts.begin(),wood.cuts.end(),[&](const auto& c){return c.id==q.freshId;})) return false;
    for (const auto& entry:q.prior)
        if (!entry.cut || !std::isfinite(entry.used) || entry.used<0 || entry.used>q.limit ||
            std::count_if(q.prior.begin(),q.prior.end(),[&](const auto& item){return item.cut==entry.cut;})!=1)
            return false;
    for (const auto& side:s.sides)
        if (!std::isfinite(norm(side.normal)) || norm(side.normal)<minStep || !std::isfinite(side.limit))
            return false;
    return true;
}
}

TreeCutPlan TreeCutRules::Plan(const TreeMaterial& source,const TreeCutRequest& q) {
    if (!valid(source,q)) return {};
    const auto& stroke=q.stroke;
    const auto planes=blade(stroke,stroke.begin,stroke.end);
    std::vector<Front> fronts;
    for (const auto& part:source.solid) {
        auto piece=G::Intersect(part,planes);
        if (!piece) continue;
        const auto span=extent(*piece,stroke.travel);
        Front front{std::move(*piece),span,0};
        front.cut=findOpening(source,q,front);
        fronts.push_back(std::move(front));
    }
    if (fronts.empty()) return {TreeCutDecision::Clear,1.,{},{},0};
    std::sort(fronts.begin(),fronts.end(),[](const Front& a,const Front& b){
        return a.depth.low<b.depth.low || (a.depth.low==b.depth.low && a.cut<b.cut);
    });
    const auto first=fronts.front().depth.low;
    if (q.supported || source.kind==TimberKind::Stump ||
        (source.kind==TimberKind::Log && !stroke.vertical)) return blocked(stroke,first);

    // Merge depth intervals for each cut. Adjacent convex cells charge a
    // single blade advance; a gap already cut out costs no new penetration.
    struct Progress { std::uint64_t id; double end,remaining; };
    std::vector<Progress> progress;
    TreeCutPlan plan;
    double stop=std::numeric_limits<double>::infinity();
    for (auto& f:fronts) {
        auto it=std::find_if(progress.begin(),progress.end(),[&](auto p){return p.id==f.cut;});
        if (it==progress.end()) {
            progress.push_back({f.cut,f.depth.low,q.limit-prior(q,f.cut)});
            it=progress.end()-1;
        }
        const double from=std::max(it->end,f.depth.low);
        const double added=std::max(0.,f.depth.high-from);
        if (added>it->remaining+1.e-12) stop=std::min(stop,from+it->remaining);
        it->end=std::max(it->end,f.depth.high);
        it->remaining=std::max(0.,it->remaining-added);
    }

    if (std::isfinite(stop)) return blocked(stroke,stop);
    auto wood=source;
    wood.solid.clear();
    for (const auto& cell:source.solid) {
        auto parts=G::Subtract(cell,planes);
        for (auto& kept:parts) wood.solid.push_back(std::move(kept));
    }
    for (auto& front:fronts) {
        auto cut=std::find_if(wood.cuts.begin(),wood.cuts.end(),[&](const auto& gap){return gap.id==front.cut;});
        if (cut==wood.cuts.end()) {
            const auto axis=extent(front.removed,{0,0,1});
            wood.cuts.push_back({front.cut,(axis.low+axis.high)*.5,{}});
            cut=wood.cuts.end()-1;
        }
        cut->removed.push_back(std::move(front.removed));
    }
    double anchor=0;
    for (const auto& p:progress) {
        const auto cut=std::find_if(wood.cuts.begin(),wood.cuts.end(),[&](const auto& gap){return gap.id==p.id;});
        const auto projection=G::Projection(wood.outline,cut->removed);
        if (!projection) return {};
        plan.charged.push_back({p.id,q.limit-prior(q,p.id)-p.remaining});
        // Only an interior anchor can sever this piece. A previously split
        // opening may exceed the threshold on both caps without another break.
        if (!plan.breakCut && projection->exceeds &&
            wood.base+minStep<cut->anchor && cut->anchor<wood.top-minStep) {
            plan.breakCut=p.id;
            anchor=cut->anchor;
        }
    }
    if (plan.breakCut) {
        plan.result=split(wood,anchor,q.minimumBridgeArea);
        if (plan.result.empty()) return blocked(stroke,first);
        plan.decision=TreeCutDecision::Severed;
    } else {
        if (!G::ValidateMaterial(wood,q.minimumBridgeArea)) return blocked(stroke,first);
        plan.decision=TreeCutDecision::Carved;
        plan.result.push_back(std::move(wood));
    }
    plan.fraction=1.;
    return plan;
}

std::optional<TreeMaterial> TreeCutRules::Thin(const TreeMaterial& source,double scale,
                                                double minimumBridgeArea,bool supported) {
    if (!std::isfinite(scale) || scale<0 || scale>1 ||
        !G::ValidateMaterial(source,minimumBridgeArea)) return {};
    if (supported || scale==1) return source;
    double low=scale,high=1;
    TreeMaterial safe=source;
    for (int step=0;step<32 && high-low>minStep;++step) {
        const double target=step ? (low+high)*.5 : low;
        auto hull=source.outline;
        for (auto& p:hull) p=scaled(p,target);
        const auto body=G::Prism(source.lineage,hull,source.base,source.top);
        if (body) {
            auto candidate=retained(source,G::Planes(body->solid[0]));
            candidate.outline=std::move(hull);
            if (G::ValidateMaterial(candidate,minimumBridgeArea) &&
                G::Volume(body->solid[0])>=minimumBridgeArea*(source.top-source.base)) {
                safe=std::move(candidate);
                high=target;
                continue;
            }
        }
        low=target;
    }
    return safe;
}

std::optional<Vec3d> TreeCutRules::FallDirection(Vec3d motion,Vec3d lockedForward,Vec3d radialUp) {
    if (!std::isfinite(norm(radialUp)) || std::abs(norm(radialUp)-1.)>1.e-8 ||
        !std::isfinite(norm(motion)) || !std::isfinite(norm(lockedForward))) return {};
    auto project=[&](Vec3d p){return minus(p,scaled(radialUp,scalar(radialUp,p)));};
    auto direction=project(motion);
    if (norm(direction)<=minStep) direction=project(lockedForward);
    if (norm(direction)<=minStep) return {};
    return scaled(direction,1./norm(direction));
}
}
