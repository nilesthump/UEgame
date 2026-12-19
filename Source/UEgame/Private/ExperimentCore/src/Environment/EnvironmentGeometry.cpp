#include "experiment/Environment/EnvironmentGeometry.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace experiment {
namespace {
Vec3d Sub(Vec3d a, Vec3d b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec3d Add(Vec3d a, Vec3d b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Vec3d Mul(Vec3d a, double scale) { return {a.x*scale,a.y*scale,a.z*scale}; }
Vec3d Cross(Vec3d a, Vec3d b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
double Dot(Vec3d a, Vec3d b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
double Norm2(Vec3d a) { return Dot(a,a); }
bool Finite(Vec3d a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

std::optional<Vec3d> Interior(const EnvironmentCoverage& shape) {
    if (shape.points.size() < 4 || shape.faces.size() < 4) return {};
    Vec3d center{};
    for (auto point : shape.points) {
        if (!Finite(point)) return {};
        center = Add(center,point);
    }
    return Mul(center,1.0/shape.points.size());
}
double SegmentDistance2(Vec3d point, Vec3d a, Vec3d b) {
    const Vec3d edge = Sub(b,a), delta = Sub(point,a);
    return Norm2(Sub(delta,Mul(edge,std::clamp(Dot(delta,edge)/Norm2(edge),0.0,1.0))));
}
double TriangleDistance2(Vec3d point, Vec3d a, Vec3d b, Vec3d c, Vec3d n) {
    if (Dot(Cross(Sub(b,a),Sub(point,a)),n) >= 0 &&
        Dot(Cross(Sub(c,b),Sub(point,b)),n) >= 0 &&
        Dot(Cross(Sub(a,c),Sub(point,c)),n) >= 0) {
        const double d = Dot(n,Sub(point,a));
        return d*d / Norm2(n);
    }
    return std::min({SegmentDistance2(point,a,b),SegmentDistance2(point,b,c),SegmentDistance2(point,c,a)});
}
}

std::optional<std::vector<FlameVolume>> EnvironmentGeometry::BuildFlameVolumes(
    std::span<const Vec3d> anchors, Vec3d worldCenter, double intensity, double reach) {
    if (!(intensity >= 0 && intensity <= 1) || !Finite(worldCenter) || !std::isfinite(reach) ||
        reach <= 0 || anchors.empty()) return {};
    std::vector<FlameVolume> volumes;
    if (intensity == 0) return volumes;
    volumes.reserve(anchors.size());
    const double radius = reach * intensity;
    for (Vec3d anchor : anchors) {
        const Vec3d up = Sub(anchor,worldCenter);
        const double length = std::sqrt(Norm2(up));
        if (!std::isfinite(length) || length <= 0) return {};
        volumes.push_back({Add(anchor, Mul(up,0.5*radius/length)),radius});
    }
    return volumes;
}

std::optional<double> EnvironmentGeometry::Volume(const EnvironmentCoverage& shape) noexcept {
    const auto interior = Interior(shape);
    if (!interior) return {};
    // A convex hull must be closed. Bounds and a positive sum of tetrahedra
    // alone cannot detect a missing side replaced by a duplicate triangle.
    for (std::size_t i=0;i<shape.points.size();++i) {
        bool used=false;
        for (const auto& face : shape.faces)
            if (face[0]==i || face[1]==i || face[2]==i) used=true;
        if (!used) return {};
    }
    double volume = 0;
    for (const auto& face : shape.faces) {
        for (auto index : face) if (index >= shape.points.size()) return {};
        const Vec3d a = shape.points[face[0]], b = shape.points[face[1]], c = shape.points[face[2]];
        for (unsigned edge=0;edge<3;++edge) {
            const auto u=face[edge],v=face[(edge+1)%3];
            unsigned occurrences=0;
            for (const auto& other : shape.faces) {
                const auto has=[&](std::uint32_t index) {
                    return other[0]==index || other[1]==index || other[2]==index;
                };
                if (has(u) && has(v)) ++occurrences;
            }
            if (u==v || occurrences!=2) return {};
        }
        const Vec3d n=Cross(Sub(b,a),Sub(c,a));
        const double side=Dot(n,Sub(*interior,a))>=0 ? 1.0 : -1.0;
        const double epsilon=1.e-8*std::sqrt(Norm2(n));
        for (auto p : shape.points) if (side*Dot(n,Sub(p,a)) < -epsilon) return {};
        const double tetra = std::abs(Dot(Sub(a,*interior),Cross(Sub(b,a),Sub(c,a))));
        if (!(tetra > 0)) return {};
        volume += tetra / 6.0;
    }
    if (!std::isfinite(volume) || volume <= 0) return {};
    return volume;
}

std::optional<double> EnvironmentGeometry::Gap(const FlameVolume& volume, const EnvironmentCoverage& shape) noexcept {
    if (!Volume(shape)) return {};
    return GapOnFrozenHull(volume,shape);
}

std::optional<double> EnvironmentGeometry::GapOnFrozenHull(
    const FlameVolume& volume, const EnvironmentCoverage& shape) noexcept {
    const auto inside = Interior(shape);
    if (!inside || !Finite(volume.center) || !std::isfinite(volume.radius) || volume.radius < 0) return {};
    double nearest2 = std::numeric_limits<double>::infinity();
    bool outside = false;
    for (const auto& face : shape.faces) {
        for (auto index : face) if (index >= shape.points.size()) return {};
        const Vec3d a = shape.points[face[0]], b = shape.points[face[1]], c = shape.points[face[2]];
        const Vec3d normal = Cross(Sub(b,a),Sub(c,a));
        if (!(Norm2(normal) > 0)) return {};
        if (Dot(normal,Sub(*inside,a)) * Dot(normal,Sub(volume.center,a)) < 0) outside = true;
        nearest2 = std::min(nearest2,TriangleDistance2(volume.center,a,b,c,normal));
    }
    if (!std::isfinite(nearest2)) return {};
    return (outside ? std::sqrt(nearest2) : 0.0) - volume.radius;
}

std::optional<ContactPrefixResult> EnvironmentGeometry::FindContactPrefix(
    const std::function<std::optional<double>(double)>& sample, double bound, double tolerance) {
    if (!sample || !std::isfinite(bound) || bound < 0 || !std::isfinite(tolerance) || tolerance <= 0) return {};
    // Conservative advancement skips only intervals provably separated. The
    // tolerance is geometric, so tangent contact also terminates. Inconclusive
    // numerical work is a fault, never an ignition or a guessed clear path.
    double alpha = 0;
    for (unsigned i = 0; i < 4096; ++i) {
        const auto gap = sample(alpha);
        if (!gap || !std::isfinite(*gap)) return {};
        if (*gap <= tolerance) return ContactPrefixResult{true,alpha};
        if (alpha == 1 || bound == 0 || *gap > bound*(1-alpha) + tolerance)
            return ContactPrefixResult{false,1};
        const double next = std::min(1.0,alpha + (*gap - tolerance * 0.5)/bound);
        if (!(next > alpha)) return {};
        alpha = next;
    }
    return {};
}

std::optional<EnvironmentPartition> EnvironmentGeometry::PartitionCoverage(
    const EnvironmentFuel& source, double afterBurnVolume, std::span<const RetainedCoverage> targets,
    double relativeTolerance) {
    if (!EnvironmentRules::Valid(source) || !std::isfinite(afterBurnVolume) || afterBurnVolume < 0 ||
        !(relativeTolerance > 0 && relativeTolerance < 0.01)) return {};
    if (targets.empty()) return EnvironmentPartition{{},source.remaining};
    if (afterBurnVolume==0) return {};
    double total = 0;
    for (std::size_t i = 0; i < targets.size(); ++i) {
        const auto& target = targets[i];
        if (target.target.lineage != source.id.lineage || !target.target.region ||
            !(target.volume > 0) || !std::isfinite(target.volume)) return {};
        for (std::size_t j = 0; j < i; ++j) if (target.target == targets[j].target) return {};
        total += target.volume;
    }
    if (!std::isfinite(total) || total > afterBurnVolume*(1.0 + relativeTolerance)) return {};
    EnvironmentPartition result;
    const double base = std::max(total,afterBurnVolume);
    result.removedRemaining = source.remaining * ((base - total) / base);
    double balance = result.removedRemaining;
    for (const auto& target : targets) {
        const double ratio = target.volume / base;
        auto child = source;
        child.id = target.target;
        child.capacity *= ratio;
        child.remaining *= ratio;
        child.rate *= ratio;
        if (!EnvironmentRules::Valid(child)) return {};
        result.retained.push_back(child);
        balance += child.remaining;
    }
    if (std::abs(balance-source.remaining) > relativeTolerance*source.capacity) return {};
    return result;
}
}
