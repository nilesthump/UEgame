#pragma once
#include "experiment/Spherical/SphericalMath.h"
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace experiment {

// All distances are metres in the material frame. Its axis is +Z and stays
// fixed through rigid motion and splitting. Faces wind outwards.
using TreePolygon = std::vector<Vec3d>;
struct TreePlane {
    Vec3d normal;
    double limit{}; // dot(normal, p) <= limit
};
struct TreeCell {
    std::vector<TreePolygon> faces;
};
struct TreeOpening {
    std::uint64_t id{};
    double anchor{};
    std::vector<TreeCell> removed;
};
enum class TimberKind { Standing, Stump, Log };
struct TreeMaterial {
    std::uint64_t lineage{};
    TimberKind kind{};
    TreePolygon outline; // reference cross section, counter-clockwise, before subtraction
    double base{}, top{};
    std::vector<TreeCell> solid;
    std::vector<TreeOpening> cuts;
};
struct TreeProjection {
    double removed{}, section{};
    bool exceeds{};
};

class TreeCutGeometry {
public:
    static std::optional<TreeMaterial> Prism(std::uint64_t lineage, TreePolygon section,
                                             double base, double top);
    static double Volume(const TreeCell& cell);
    static bool Valid(const TreeCell& cell);
    static std::vector<TreePlane> Planes(const TreeCell& cell);
    static std::optional<TreeCell> Intersect(const TreeCell& cell, std::span<const TreePlane> planes);
    static std::vector<TreeCell> Subtract(const TreeCell& cell, std::span<const TreePlane> planes);
    static std::optional<TreeProjection> Projection(const TreePolygon& outline,
                                                      std::span<const TreeCell> removed);
    static bool Connected(std::span<const TreeCell> cells, double minContactArea);
    static bool ValidateMaterial(const TreeMaterial& wood, double minContactArea);
};
}
