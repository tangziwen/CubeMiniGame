#include "ScenerySystem.h"
#include "Rail/RailSystem.h"
#include <algorithm>
#include <cmath>

namespace tzw
{
namespace
{
// Shared faces are legal, including after a round trip through a rotated group.
constexpr float Epsilon = .001f;

struct Section
{
    vec2 center, x, z;
    float halfX, halfZ;

    float projectedRadius(vec2 axis) const
    {
        return halfX * std::abs(vec2::DotProduct(x, axis)) + halfZ * std::abs(vec2::DotProduct(z, axis));
    }

    bool overlapsCircle(vec2 point, float radius) const
    {
        const vec2 delta = point - center;
        const float dx = std::max(0.f, std::abs(vec2::DotProduct(delta, x)) - halfX);
        const float dz = std::max(0.f, std::abs(vec2::DotProduct(delta, z)) - halfZ);
        return dx * dx + dz * dz < (radius - Epsilon) * (radius - Epsilon);
    }
};

struct Solid
{
    Section base;
    float bottom, top, reach;
    bool wedge, round, wall;

    Section atHeight(float y) const
    {
        if (!wedge)
            return base;
        // The wedge rises towards local +Z, matching the picking plane.
        const float trim = base.halfZ * (y - bottom) / (top - bottom);
        return {base.center + base.z * trim, base.x, base.z, base.halfX, base.halfZ - trim};
    }

    bool overlaps(const Solid& other) const
    {
        const float y = std::max(bottom, other.bottom);
        if (std::min(top, other.top) - y <= Epsilon ||
            std::abs(base.center.x - other.base.center.x) >= reach + other.reach ||
            std::abs(base.center.y - other.base.center.y) >= reach + other.reach)
            return false;

        // All supported sections are constant or shrink upwards. Only the
        // lowest shared slice can have the largest horizontal intersection.
        const Section a = atHeight(y), b = other.atHeight(y);
        const vec2 delta = b.center - a.center;
        if (round && other.round)
            return delta.length() < a.halfX + b.halfX - Epsilon;
        if (round)
            return b.overlapsCircle(a.center, a.halfX);
        if (other.round)
            return a.overlapsCircle(b.center, b.halfX);

        for (vec2 axis : {a.x, a.z, b.x, b.z})
            if (std::abs(vec2::DotProduct(delta, axis)) >= a.projectedRadius(axis) + b.projectedRadius(axis) - Epsilon)
                return false;

        // Wall sockets meet at the panel centre lines. Their thickness
        // intentionally overlaps at a square corner, never at a crossing.
        if (wall && other.wall && std::abs(vec2::DotProduct(a.x, b.x)) < Epsilon &&
            std::abs(std::abs(vec2::DotProduct(delta, a.x)) - a.halfX) < Epsilon &&
            std::abs(std::abs(vec2::DotProduct(delta, b.x)) - b.halfX) < Epsilon)
            return false;
        return true;
    }
};

void appendSolids(std::vector<Solid>& solids, const SceneryDefinition& def, SceneryPose pose)
{
    const vec3 axis = SceneryPose{{}, pose.yaw}.transform({1,0,0});
    const vec2 x(axis.x, axis.z), z(-axis.z, axis.x);
    for (const auto& piece : def.pieces)
    {
        const vec3 p = pose.transform(piece.center);
        const vec3 h = piece.size * .5f;
        const bool round = piece.shape == "Cylinder" && std::abs(h.x - h.z) < Epsilon;
        solids.push_back({{{p.x, p.z}, x, z, h.x, h.z}, p.y - h.y, p.y + h.y, h.x + h.z,
                          piece.shape == "Wedge", round, def.id == "wall"});
    }
}

struct Occupancy
{
    explicit Occupancy(const ScenerySystem& scene, int moving = 0) : system(scene)
    {
        occupied.reserve(system.nodes().size());
        for (const auto& [id, node] : system.nodes())
        {
            if (node.isGroup() || id == moving || (moving && node.parent == moving))
                continue;
            appendSolids(occupied, *system.findDefinition(node.definition), system.worldPose(id));
        }
    }

    bool overlaps() const
    {
        for (const auto& part : candidate)
            for (const auto& other : occupied)
                if (part.overlaps(other))
                    return true;
        return false;
    }

    SceneryConflict check(const SceneryDefinition& def, SceneryPose pose)
    {
        candidate.clear();
        if (def.isTemplate())
        {
            for (const auto& member : def.members)
                appendSolids(candidate, *system.findDefinition(member.definition), pose.compose(member.local));
        }
        else
            appendSolids(candidate, def, pose);
        if (overlaps())
            return SceneryConflict::Overlap;
        if (def.trackKit && (!system.rail() || !system.rail()->planStationModule(def, pose, false)))
            return SceneryConflict::Track;
        return SceneryConflict::None;
    }

    const ScenerySystem& system;
    std::vector<Solid> occupied, candidate;
};
}

SceneryConflict ScenerySystem::placementConflict(const SceneryDefinition& def, SceneryPose pose) const
{
    return Occupancy(*this).check(def, pose);
}

SceneryConflict ScenerySystem::transformConflict(int source, SceneryPose pose, bool copy) const
{
    const auto* node = find(source);
    if (!node || (!copy && !canMove(source)))
        return SceneryConflict::Connected;
    Occupancy space(*this, copy ? 0 : source);
    if (node->isGroup())
    {
        for (const auto& [id, child] : m_nodes)
            if (child.parent == source)
                appendSolids(space.candidate, *findDefinition(child.definition), pose.compose(child.local));
    }
    else
        appendSolids(space.candidate, *findDefinition(node->definition), pose);
    if (space.overlaps())
        return SceneryConflict::Overlap;
    if (copy && node->station && m_rail && !m_rail->canCopyStationTracks(source, pose.position - node->local.position))
        return SceneryConflict::Track;
    return SceneryConflict::None;
}

std::vector<bool> ScenerySystem::blockedPlacements(const SceneryDefinition& def, const std::vector<SceneryPose>& poses) const
{
    Occupancy space(*this);
    std::vector<bool> blocked;
    blocked.reserve(poses.size());
    for (const auto& pose : poses)
    {
        const bool skip = space.check(def, pose) != SceneryConflict::None;
        blocked.push_back(skip);
        // Reserve in stamp order so a grid finer than the part cannot double-book a cell.
        if (!skip)
            space.occupied.insert(space.occupied.end(), space.candidate.begin(), space.candidate.end());
    }
    return blocked;
}
}
