#pragma once
#include "experiment/Trees/TreeCutGeometry.h"

namespace experiment {

// A finite convex part of the swept blade. The front advances from begin
// to end in direction travel. The trailing interval only identifies openings.
struct TreeStroke {
    std::vector<TreePlane> sides;
    Vec3d travel{};
    double begin{}, end{}, trailing{};
    bool vertical{};
};
struct TreeAllowance {
    std::uint64_t cut{};
    double used{};
};
struct TreeCutRequest {
    TreeStroke stroke;
    std::span<const TreeAllowance> prior;
    std::uint64_t freshId{};
    double limit{}, minimumBridgeArea{};
    bool supported{};
};
enum class TreeCutDecision { Clear, Blocked, Carved, Severed, Unresolved };
struct TreeCutPlan {
    TreeCutDecision decision{TreeCutDecision::Unresolved};
    double fraction{}; // common rigid sword prefix, including approach before first contact
    std::vector<TreeMaterial> result;
    std::vector<TreeAllowance> charged;
    std::uint64_t breakCut{};
};

class TreeCutRules {
public:
    static TreeCutPlan Plan(const TreeMaterial& source, const TreeCutRequest& request);
    // scale refers to the current uncut outline. A support or a connection
    // limit may clamp a valid burn to zero change, never to a sever.
    static std::optional<TreeMaterial> Thin(const TreeMaterial& source, double scale,
                                             double minimumBridgeArea, bool supported);
    static std::optional<Vec3d> FallDirection(Vec3d motion, Vec3d lockedForward, Vec3d radialUp);
};
}
