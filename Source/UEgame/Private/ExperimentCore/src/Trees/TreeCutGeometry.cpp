#include "experiment/Trees/TreeCutGeometry.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace experiment {
namespace {
constexpr double epsilon = 1.e-9;
bool finitePoint(Vec3d p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
Vec3d add(Vec3d a, Vec3d b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Vec3d sub(Vec3d a, Vec3d b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec3d scale(Vec3d a, double s) { return {a.x*s,a.y*s,a.z*s}; }
double dot(Vec3d a, Vec3d b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec3d cross(Vec3d a, Vec3d b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
double length(Vec3d a) { return std::sqrt(dot(a,a)); }
Vec3d normal(Vec3d a) { return scale(a,1./length(a)); }
TreePlane reversed(TreePlane p) { return {scale(p.normal,-1.),-p.limit}; }
bool near(Vec3d a, Vec3d b) { return length(sub(a,b)) <= epsilon; }
Vec3d areaNormal(const TreePolygon& points) {
    Vec3d sum;
    for (std::size_t i=2;i<points.size();++i)
        sum=add(sum,cross(sub(points[i-1],points.front()),sub(points[i],points.front())));
    return scale(sum,.5);
}
bool validOutline(const TreePolygon& outline) {
    if (outline.size()<3 || areaNormal(outline).z<=epsilon*epsilon) return false;
    for (std::size_t i=0;i<outline.size();++i) {
        const auto a=outline[i], b=outline[(i+1)%outline.size()];
        if (!finitePoint(a) || a.z!=0 || near(a,b)) return false;
        for (const auto p: outline)
            if (cross(sub(b,a),sub(p,a)).z < -epsilon*length(sub(b,a))) return false;
    }
    return true;
}
TreePlane edgePlane(Vec3d a, Vec3d b) {
    const auto n=normal({b.y-a.y,a.x-b.x,0});
    return {n,dot(n,a)};
}
void append(TreePolygon& output, Vec3d point) {
    if (output.empty() || !near(output.back(),point)) output.push_back(point);
}
TreePolygon clipped(const TreePolygon& poly, TreePlane plane) {
    TreePolygon out;
    if (poly.empty()) return out;
    auto distance=[&](Vec3d p) {
        const double d=dot(p,plane.normal)-plane.limit;
        return std::abs(d)<=epsilon ? 0. : d;
    };
    auto a=poly.back();
    double da=distance(a);
    for (const auto b: poly) {
        const auto db=distance(b);
        if (da*db < 0) append(out,add(a,scale(sub(b,a),da/(da-db))));
        if (db<=0) append(out,b);
        a=b;
        da=db;
    }
    if (out.size()>1 && near(out.front(),out.back())) out.pop_back();
    if (out.size()<3 || length(areaNormal(out))<=epsilon*epsilon) out.clear();
    return out;
}
bool clipCell(TreeCell& cell, TreePlane plane) {
    const auto normalLength=length(plane.normal);
    if (!std::isfinite(normalLength) || normalLength<=epsilon || !std::isfinite(plane.limit)) return false;
    plane={scale(plane.normal,1./normalLength),plane.limit/normalLength};
    bool inside=false,outside=false;
    for (const auto& face:cell.faces)
        for (const auto p:face) {
            const auto d=dot(p,plane.normal)-plane.limit;
            inside|=d < -epsilon;
            outside|=d > epsilon;
        }
    if (!inside) return false;
    if (!outside) return true;

    TreePolygon cap;
    std::vector<TreePolygon> faces;
    for (const auto& face:cell.faces) {
        auto part=clipped(face,plane);
        if (part.empty()) continue;
        for (const auto v:part) {
            if (std::abs(dot(v,plane.normal)-plane.limit)<=epsilon &&
                std::none_of(cap.begin(),cap.end(),[&](Vec3d q){return near(v,q);})) cap.push_back(v);
        }
        faces.push_back(std::move(part));
    }
    if (cap.size()<3) return false;
    Vec3d center;
    for (const auto p:cap) center=add(center,p);
    center=scale(center,1./double(cap.size()));
    const Vec3d x=normal(sub(cap.front(),center)), y=cross(plane.normal,x);
    auto angle=[&](Vec3d p) { return std::atan2(dot(sub(p,center),y),dot(sub(p,center),x)); };
    std::sort(cap.begin(),cap.end(),[&](Vec3d a,Vec3d b){ return angle(a)<angle(b); });
    faces.push_back(std::move(cap));
    cell.faces=std::move(faces);
    return cell.faces.size()>=4 && TreeCutGeometry::Volume(cell)>epsilon*epsilon*epsilon;
}

TreePolygon footprint(const TreeCell& cell) {
    TreePolygon points, hull;
    for (const auto& face:cell.faces)
        for (auto p:face) points.push_back({p.x,p.y,0});
    std::sort(points.begin(),points.end(),[](Vec3d a,Vec3d b){
        return a.x<b.x || (a.x==b.x && a.y<b.y);
    });
    points.erase(std::unique(points.begin(),points.end()),points.end());
    if (points.size()<3) return {};
    auto appendHull=[&](Vec3d p,std::size_t start) {
        while (hull.size()>=start+2) {
            const auto a=hull[hull.size()-2], b=hull.back();
            if (cross(sub(b,a),sub(p,a)).z>0) break;
            hull.pop_back();
        }
        hull.push_back(p);
    };
    for (auto p:points) appendHull(p,0);
    const auto start=hull.size()-1;
    for (auto i=points.size()-1;i>0;--i) appendHull(points[i-1],start);
    hull.pop_back();
    return hull;
}
void removeOverlap(const TreePolygon& input, const TreePolygon& cover,
                   std::vector<TreePolygon>& output) {
    auto leftover=input;
    for (std::size_t i=0;i<cover.size() && !leftover.empty();++i) {
        const auto plane=edgePlane(cover[i],cover[(i+1)%cover.size()]);
        auto outside=clipped(leftover,reversed(plane));
        if (!outside.empty()) output.push_back(std::move(outside));
        leftover=clipped(leftover,plane);
    }
}

// Closed cells touching only along an edge or a point do not hold a tree.
bool connectedFaces(const TreeCell& a, const TreeCell& b, double minArea) {
    const auto planes=TreeCutGeometry::Planes(b);
    for (const auto& face:a.faces) {
        const auto n=normal(areaNormal(face));
        if (std::none_of(planes.begin(),planes.end(),[&](TreePlane plane){
            return dot(n,plane.normal)<-1.+epsilon &&
                std::abs(dot(plane.normal,face[0])-plane.limit)<epsilon;
        })) continue;
        auto overlap=face;
        for (const auto plane:planes) {
            overlap=clipped(overlap,plane);
            if (overlap.empty()) break;
        }
        if (!overlap.empty() && length(areaNormal(overlap))>=minArea) return true;
    }
    return false;
}
}

std::optional<TreeMaterial> TreeCutGeometry::Prism(std::uint64_t lineage, TreePolygon section,
                                                  double base, double top) {
    if (!lineage || !validOutline(section) || !std::isfinite(base) || !std::isfinite(top) ||
        top-base<=epsilon) return {};
    TreeCell body;
    auto bottom=section, upper=section;
    for (auto& p:bottom) p.z=base;
    for (auto& p:upper) p.z=top;
    for (std::size_t i=0;i<section.size();++i) {
        const auto j=(i+1)%section.size();
        body.faces.push_back({bottom[i],bottom[j],upper[j],upper[i]});
    }
    std::reverse(bottom.begin(),bottom.end());
    body.faces.push_back(std::move(bottom));
    body.faces.push_back(std::move(upper));
    if (!Valid(body)) return {};
    return TreeMaterial{lineage,TimberKind::Standing,std::move(section),base,top,{std::move(body)},{}};
}

double TreeCutGeometry::Volume(const TreeCell& cell) {
    double total=0;
    for (const auto& face:cell.faces)
        if (!face.empty()) total+=dot(face[0],areaNormal(face));
    return total/3.;
}

std::vector<TreePlane> TreeCutGeometry::Planes(const TreeCell& cell) {
    std::vector<TreePlane> planes;
    for (const auto& face:cell.faces) {
        if (face.size()<3) return {};
        const auto n=normal(areaNormal(face));
        planes.push_back({n,dot(n,face[0])});
    }
    return planes;
}

bool TreeCutGeometry::Valid(const TreeCell& cell) {
    if (cell.faces.size()<4 || !std::isfinite(Volume(cell)) || Volume(cell)<=epsilon*epsilon*epsilon)
        return false;
    const auto planes=Planes(cell);
    if (planes.size()!=cell.faces.size()) return false;
    for (std::size_t i=0;i<cell.faces.size();++i) {
        const auto& f=cell.faces[i];
        for (std::size_t j=0;j<f.size();++j) {
            const auto p=f[j], q=f[(j+1)%f.size()];
            if (!finitePoint(p) || near(p,q) || !finitePoint(planes[i].normal) ||
                std::abs(dot(p,planes[i].normal)-planes[i].limit)>epsilon) return false;
            int matched=0;
            for (std::size_t k=0;k<cell.faces.size();++k) {
                if (dot(p,planes[k].normal)>planes[k].limit+epsilon) return false;
                if (k==i) continue;
                const auto& other=cell.faces[k];
                for (std::size_t m=0;m<other.size();++m)
                    if (near(q,other[m]) && near(p,other[(m+1)%other.size()])) ++matched;
            }
            if (matched!=1) return false;
        }
    }
    return true;
}

std::optional<TreeCell> TreeCutGeometry::Intersect(const TreeCell& cell, std::span<const TreePlane> planes) {
    TreeCell result=cell;
    for (const auto& plane:planes)
        if (!clipCell(result,plane)) return {};
    return result;
}

std::vector<TreeCell> TreeCutGeometry::Subtract(const TreeCell& cell, std::span<const TreePlane> planes) {
    TreeCell inside=cell;
    std::vector<TreeCell> outside;
    for (const auto& plane:planes) {
        auto part=inside;
        if (clipCell(part,reversed(plane))) outside.push_back(std::move(part));
        if (!clipCell(inside,plane)) return {cell};
    }
    return outside;
}

std::optional<TreeProjection> TreeCutGeometry::Projection(const TreePolygon& outline,
                                                         std::span<const TreeCell> removed) {
    if (!validOutline(outline)) return {};
    std::vector<TreePolygon> pieces;
    for (const auto& cell:removed) {
        if (!Valid(cell)) return {};
        auto shape=footprint(cell);
        for (std::size_t i=0;i<outline.size();++i)
            shape=clipped(shape,edgePlane(outline[i],outline[(i+1)%outline.size()]));
        if (shape.empty()) continue;
        std::vector<TreePolygon> rest{std::move(shape)};
        for (const auto& covered:pieces) {
            std::vector<TreePolygon> next;
            for (const auto& part:rest) removeOverlap(part,covered,next);
            rest=std::move(next);
            if (rest.empty()) break;
        }
        for (auto& p:rest) pieces.push_back(std::move(p));
    }
    const double section=areaNormal(outline).z;
    double area=0;
    for (const auto& piece:pieces) area+=areaNormal(piece).z;
    const double error=64*std::numeric_limits<double>::epsilon()*(1.+double(pieces.size()))*section;
    const double difference=5.*area-4.*section;
    if (!std::isfinite(area) || area<0 || area>section+error ||
        (difference!=0 && std::abs(difference)<=error)) return {};
    return TreeProjection{area,section,difference>0};
}

bool TreeCutGeometry::Connected(std::span<const TreeCell> cells, double minContactArea) {
    if (cells.empty() || !std::isfinite(minContactArea) || minContactArea<=0) return false;
    std::vector<bool> seen(cells.size(),false);
    std::vector<std::size_t> work{0};
    seen[0]=true;
    for (std::size_t i=0;i<work.size();++i)
        for (std::size_t j=0;j<cells.size();++j)
            if (!seen[j] && connectedFaces(cells[work[i]],cells[j],minContactArea)) {
                seen[j]=true;
                work.push_back(j);
            }
    return work.size()==cells.size();
}

bool TreeCutGeometry::ValidateMaterial(const TreeMaterial& wood, double minContactArea) {
    if (!wood.lineage || !std::isfinite(wood.base) || !std::isfinite(wood.top) ||
        wood.top<=wood.base || !validOutline(wood.outline)) return false;
    const auto full=Prism(wood.lineage,wood.outline,wood.base,wood.top);
    if (!full) return false;
    const auto limits=Planes(full->solid[0]);
    double sum=0;
    struct Part { const TreeCell* cell; Vec3d low,high; };
    std::vector<Part> inspected;
    auto check=[&](const TreeCell& cell) {
        if (!Valid(cell)) return false;
        Vec3d low=cell.faces[0][0],high=low;
        for (const auto& f:cell.faces) for (const auto p:f) {
            low={std::min(p.x,low.x),std::min(p.y,low.y),std::min(p.z,low.z)};
            high={std::max(p.x,high.x),std::max(p.y,high.y),std::max(p.z,high.z)};
            for (auto limit:limits)
                if (dot(limit.normal,p)>limit.limit+epsilon) return false;
        }
        // A volume sum alone masks a missing piece replaced by a duplicate.
        // Touching caps are legal, shared interior is not, including across cuts.
        const auto planes=Planes(cell);
        for (const auto& old:inspected) {
            if (old.high.x<=low.x+epsilon || high.x<=old.low.x+epsilon ||
                old.high.y<=low.y+epsilon || high.y<=old.low.y+epsilon ||
                old.high.z<=low.z+epsilon || high.z<=old.low.z+epsilon) continue;
            if (Intersect(*old.cell,planes)) return false;
        }
        inspected.push_back({&cell,low,high});
        sum+=Volume(cell);
        return true;
    };
    if (!std::all_of(wood.solid.begin(),wood.solid.end(),check)) return false;
    for (const auto& cut:wood.cuts) {
        if (!cut.id || cut.removed.empty() || !std::isfinite(cut.anchor) ||
            !std::all_of(cut.removed.begin(),cut.removed.end(),check) ||
            std::count_if(wood.cuts.begin(),wood.cuts.end(),[&](const auto& other){return cut.id==other.id;})!=1)
            return false;
    }
    return std::abs(sum-Volume(full->solid[0]))<=epsilon*(1.+sum) && Connected(wood.solid,minContactArea);
}
}
