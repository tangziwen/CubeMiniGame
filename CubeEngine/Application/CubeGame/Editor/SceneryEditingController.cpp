#include "SceneryEditingController.h"
#include "BuilderPicking.h"
#include "BulldozerTarget.h"
#include "EditorState.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/Rail/RailSystem.h"
#include "CubeGame/SceneryVisuals.h"
#include "2D/NotificationSystem.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "Scene/ScenePickingSystem.h"
#include "Scene/SceneMgr.h"
#include <algorithm>
#include <cmath>

namespace tzw
{
namespace
{
const char* conflictHint(SceneryConflict conflict)
{
    switch (conflict)
    {
    case SceneryConflict::Overlap:
        return u8"与已有部件重叠";
    case SceneryConflict::Track:
        return u8"轨道冲突";
    case SceneryConflict::Connected:
        return u8"车站仍连接外部轨道";
    default:
        return "";
    }
}

bool socketVisible(const ScenerySystem& system, const TerrainEditSystem& terrain, const Ray& ray,
                   int owner, vec3 position, int moving)
{
    const vec3 delta = position - ray.origin();
    float dist = delta.length();
    if (dist < .001f || vec3::DotProduct(delta, ray.direction()) <= 0)
        return false;
    const Ray sight(ray.origin(), delta / dist);
    dist -= .01f;
    vec3 surface;
    return !terrain.raycast(sight.origin(), sight.direction(), dist, surface) && !system.pick(sight, dist, owner, moving);
}

}

void SceneryEditingController::cancel()
{
    gizmo.cancel();
    drawing = hasStart = false;
    preview = {};
    previewBlocked = false;
    socketMarkers.clear();
    demolitionLabel.clear();
    placementHint.clear();
    m_lastGroup = 0;
}

void SceneryEditingController::choose(EditorState& state, const std::string& id)
{
    cancel();
    selected = 0;
    definition = id;
    state.setMode(state.inGroup() ? EditorMode::GroupPlaceObject : EditorMode::PlaceObject);
    brush = Brush::Single;
}

bool SceneryEditingController::enter(EditorState& state, const ScenerySystem& system, int group)
{
    if (state.mode() != EditorMode::None || !system.find(group) || !system.find(group)->isGroup())
        return false;
    cancel();
    selected = 0;
    state.m_groupId = group;
    state.m_mode = EditorMode::GroupInspect;
    fixedLevel = true;
    height = yaw = 0;
    return true;
}

void SceneryEditingController::leave(EditorState& state, ScenerySystem& system)
{
    if (!state.inGroup())
        return;
    cancel();
    const int group = state.groupId();
    selected = system.childCount(group) ? group : 0;
    if (!selected && system.find(group))
        system.remove(group);
    state.m_groupId = 0;
    state.m_mode = EditorMode::None;
    state.clear();
    fixedLevel = false;
    height = yaw = 0;
}

void SceneryEditingController::inspect(EditorState& state, const ScenerySystem& system, int leaf)
{
    if (!state.canInspect())
        return;
    const int target = system.resolveTarget(leaf, state.groupId());
    if (leaf && !target)
        return;
    const auto now = std::chrono::steady_clock::now();
    if (target && target != leaf && target == selected && target == m_lastGroup &&
        now - m_lastClick < std::chrono::milliseconds(420))
    {
        enter(state, system, target);
        return;
    }
    selected = target;
    m_lastGroup = target != leaf ? target : 0;
    m_lastClick = now;
}

bool SceneryEditingController::assign(EditorState& state, ScenerySystem& system, int leaf)
{
    const auto* target = system.find(leaf);
    if (state.mode() != EditorMode::AssignToGroup || !target || !target->parent ||
        !system.joinGroup(selected, target->parent))
        return false;
    selected = target->parent;
    state.clear();
    cancel();
    return true;
}

bool SceneryEditingController::transformSelection(const EditorState& state, ScenerySystem& system, vec3 worldPosition,
                                                  const SceneryPose* snapped)
{
    if (state.mode() == EditorMode::GroupSetPivot)
        return system.setPivot(state.groupId(), worldPosition);
    const auto* node = system.find(selected);
    if (!node || node->parent != state.groupId())
        return false;
    const SceneryPose world = snapped && state.isMoving() ? *snapped : SceneryPose{worldPosition, system.worldPose(selected).yaw};
    if (system.transformConflict(selected, world, state.isCopying()) != SceneryConflict::None)
        return false;
    const auto local = world.relativeTo(system.worldPose(state.groupId()));
    if (state.isCopying())
    {
        const int copy = system.duplicate(selected, local.position - node->local.position);
        if (copy)
            selected = copy;
        return copy != 0;
    }
    return state.isMoving() && system.setPose(selected, local);
}

bool SceneryEditingController::removeMember(EditorState& state, ScenerySystem& system, int member, bool detach)
{
    const int group = state.groupId();
    if (!group || (!state.canInspect() && !state.isRemoving()) || !system.resolveTarget(member, group))
        return false;
    if (!(detach ? system.detach(member, group) : system.remove(member)))
        return false;
    selected = 0;
    if (!system.find(group))
        leave(state, system);
    return true;
}

void SceneryEditingController::deleteSelection(EditorState& state, ScenerySystem& system)
{
    if (!state.canInspect())
        return;
    if (state.inGroup())
        removeMember(state, system, selected, false);
    else if (const auto* node = system.find(selected); node && !node->parent)
        system.remove(selected);
    selected = 0;
    cancel();
}

SceneryEditingController::Destination SceneryEditingController::destination(
    const EditorState& state, const ScenerySystem& system, int socketOwner, const SceneryPose* pose) const
{
    if (state.inGroup())
        return {state.groupId(), false};
    const auto* def = system.findDefinition(definition);
    if (def && def->stationPart() && (smartGrouping || def->trackKit))
    {
        if (smartGrouping)
        {
            if (const auto* owner = system.find(socketOwner); owner && owner->parent && system.find(owner->parent)->station)
                return {owner->parent,false};
            if (pose)
                if (const int station = system.nearbyStation(*pose))
                    return {station,false};
        }
        if (def->groupStarter)
            return {0,true};
    }
    if (!def || def->isTemplate() || !smartGrouping)
        return {0, def && def->isTemplate()};
    if (const auto* owner = system.find(socketOwner); owner && owner->parent)
        return {owner->parent, false};
    if (!socketOwner && pose && !free && !shift && !def->stationPart())
        if (const int group = system.adjacentGroup(*def, *pose))
            return {group, false};
    return {0, def->groupStarter};
}

SceneryPose SceneryEditingController::gridPose(SceneryPose root, vec3 ground, float spacing, float angle)
{
    SceneryPose local = SceneryPose{ground}.relativeTo(root);
    local.position.x = std::round(local.position.x / spacing) * spacing;
    local.position.z = std::round(local.position.z / spacing) * spacing;
    local.yaw = angle;
    return root.compose(local);
}

SceneryPose SceneryEditingController::joinSockets(SceneryPose target, SceneryPose source)
{
    SceneryPose result{{}, target.yaw + 180.f - source.yaw};
    result.position = target.position - result.transform(source.position);
    return result;
}

std::vector<SceneryPose> SceneryEditingController::footprint(SceneryPose root, SceneryPose first,
                                                           SceneryPose last, float spacing, Brush mode)
{
    const vec3 delta = last.relativeTo(root).position - first.relativeTo(root).position;
    int x = int(std::round(delta.x / spacing)), z = int(std::round(delta.z / spacing));
    if (mode == Brush::Row)
    {
        if (std::abs(x) >= std::abs(z))
            z = 0;
        else
            x = 0;
    }
    if ((1LL + std::abs(x)) * (1LL + std::abs(z)) > 1024)
        return {};
    std::vector<SceneryPose> poses;
    for (int i = 0; i <= std::abs(x); ++i)
        for (int j = 0; j <= std::abs(z); ++j)
        {
            const vec3 local(i * (x < 0 ? -spacing : spacing), 0, j * (z < 0 ? -spacing : spacing));
            poses.push_back({first.position + SceneryPose{{}, root.yaw}.transform(local), first.yaw});
        }
    return poses;
}

SceneryPlacement SceneryEditingController::snapSocket(const ScenerySystem& system, const TerrainEditSystem& terrain,
    Camera& camera, vec2 cursor, const SceneryDefinition& def, float targetYaw, int moving,
    std::vector<SocketMarker>* markers) const
{
    if (markers)
        markers->clear();
    struct Candidate
    {
        float pixels, distance;
        int owner, index;
        vec2 screen;
        bool inReach;
        SceneryPose pose;
        const ScenerySocket* socket;
    };
    std::vector<Candidate> candidates;
    const auto eye = camera.getPos();
    const auto forward = camera.getTransform().forward();
    const auto viewport = Engine::shared()->winSize();
    auto vp = camera.getViewProjectionMatrix();
    for (const auto& [id, node] : system.nodes())
    {
        if (node.isGroup() || id == moving)
            continue;
        const auto& targets = system.findDefinition(node.definition)->sockets;
        if (targets.empty())
            continue;
        const auto ownerPose = system.worldPose(id);
        for (int i = 0; i < int(targets.size()); ++i)
        {
            const auto& target = targets[i];
            if (std::none_of(def.sockets.begin(), def.sockets.end(),
                    [&](const ScenerySocket& point) { return target.matches(point); }))
                continue;
            const SceneryPose world = ownerPose.compose(target.pose);
            const vec4 clip = vp * vec4(world.position, 1.f);
            if (clip.w < camera.getNear() || clip.w > camera.getFar())
                continue;
            const vec2 screen((clip.x / clip.w + 1.f) * .5f * viewport.x, (clip.y / clip.w + 1.f) * .5f * viewport.y);
            const float pixels = (screen - cursor).length();
            const bool retained = preview.socketOwner == id && preview.socketIndex == i;
            const bool inReach = pixels <= (retained ? 24.f : 15.f);
            if (inReach || (markers && pixels <= 76.f))
                candidates.push_back({pixels, clip.w, id, i, screen, inReach, world, &target});
        }
    }
    // Markers and snapping must share the same visibility, occupancy and tie breaks.
    std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b)
    {
        return a.pixels == b.pixels ? a.distance < b.distance : a.pixels < b.pixels;
    });
    SceneryPlacement result;
    int checked = 0;
    for (const auto& point : candidates)
    {
        // Limit extra marker queries in dense scenes, never truncate the actual snap search.
        if ((result.valid || !point.inReach) && markers && (++checked > 32 || markers->size() >= 16))
        {
            if (result.valid || point.pixels > 24.f)
                break;
            continue;
        }
        if (!socketVisible(system, terrain, Ray(eye, forward), point.owner, point.pose.position, moving) ||
            system.socketOccupied(point.owner, *point.socket, point.pose.position, moving))
            continue;
        const bool active = !result.valid && point.inReach;
        if (markers)
            markers->push_back({point.screen, active});
        if (!active)
            continue;
        float bestTurn = 361.f;
        for (const auto& source : def.sockets)
        {
            if (!point.socket->matches(source))
                continue;
            const auto joined = joinSockets(point.pose, source.pose);
            const float turn = std::abs(std::remainder(joined.yaw - targetYaw, 360.f));
            if (turn < bestTurn)
            {
                result = {joined, true, point.owner, point.index};
                bestTurn = turn;
            }
        }
        if (!markers)
            break;
    }
    return result;
}

SceneryPlacement SceneryEditingController::solve(const EditorState& state, const ScenerySystem& system,
                                                  const TerrainEditSystem& terrain, vec2 cursor)
{
    socketMarkers.clear();
    Ray ray;
    float distance;
    if (!BuilderPicking::acceptsWorldPointer(cursor) || !ScenePickingSystem::makeScreenRay(cursor, ray, &distance))
        return {};
    const int moving = state.isMoving() ? selected : 0;
    const auto* sourceNode = system.find(moving);
    const auto* def = state.isPlacing() ? system.findDefinition(definition) :
                      sourceNode ? system.findDefinition(sourceNode->definition) : nullptr;
    const SceneryPose root = system.worldPose(state.groupId());
    const bool automatic = !free && !shift;
    SceneryPlacement result;
    if (automatic && def && !def->sockets.empty() && (moving || brush == Brush::Single))
    {
        result = snapSocket(system, terrain, *g_GetCurrScene()->defaultCamera(), cursor, *def,
                            root.yaw + (sourceNode ? sourceNode->local.yaw : yaw), moving, &socketMarkers);
        if (result.valid)
            return result;
    }

    vec3 ground;
    if (fixedLevel)
    {
        if (std::abs(ray.direction().y) < .0001f)
            return {};
        const float t = (root.position.y + height - ray.origin().y) / ray.direction().y;
        if (t <= 0 || t > distance)
            return {};
        ground = ray.origin() + ray.direction() * t;
    }
    else if (!terrain.raycast(ray.origin(), ray.direction(), distance, ground))
        return {};
    result.pose = automatic ? gridPose(root, ground, step, yaw) : SceneryPose{ground, root.yaw + yaw};
    if (!fixedLevel)
    {
        if (automatic)
            terrain.surfaceHeightNear(result.pose.position, step * 2, result.pose.position.y);
        result.pose.position.y += height;
    }
    if (automatic && def && !moving && !def->stationEdges.empty() && system.rail())
    {
        SceneryPose aligned = result.pose;
        aligned.position.x = ground.x;
        aligned.position.z = ground.z;
        if (system.rail()->alignPlatform(*def,aligned))
            result.pose = aligned;
    }
    if (state.isMoving() || state.isCopying())
        result.pose.yaw = system.worldPose(selected).yaw;
    result.valid = true;
    return result;
}

SceneryPose SceneryEditingController::gizmoAnchor(const EditorState& state, const ScenerySystem& system, float top) const
{
    return {system.worldPose(selected).position + vec3(0,top,0), system.worldPose(state.groupId()).yaw};
}

bool SceneryEditingController::beginGizmo(const EditorState& state, vec2 cursor)
{
    auto* world = GameWorld::shared();
    auto* system = world->scenery();
    auto* visuals = world->sceneryVisuals();
    const auto* node = system ? system->find(selected) : nullptr;
    if (!visuals || !node || node->parent != state.groupId() || !state.canInspect() || !system->canMove(selected))
        return false;
    visuals->update(*system, {selected});
    const auto anchor = gizmoAnchor(state, *system, visuals->selectionTop());
    return gizmo.layout(*g_GetCurrScene()->defaultCamera(), anchor, cursor) && gizmo.begin(*node, cursor);
}

void SceneryEditingController::updatePreview(const EditorState& state, bool editing)
{
    auto* world = GameWorld::shared();
    auto* system = world->scenery();
    auto* visuals = world->sceneryVisuals();
    if (!system || !visuals)
        return;
    if (selected && !system->find(selected))
        selected = 0;
    const bool placing = editing && (state.isPlacing() || state.isTransforming());
    if (!placing)
        socketMarkers.clear();
    const vec2 mouse = Engine::shared()->getMousePos();
    const auto* terrain = world->getTerrainEditSystem();
    preview = placing && terrain ? solve(state, *system, *terrain, mouse) : SceneryPlacement{};
    if (!preview.valid || !Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_LEFT))
        drawing = false;

    previewBlocked = false;
    std::vector<int> outline;
    demolitionLabel.clear();
    placementHint.clear();
    if (editing && state.isRemoving() && BuilderPicking::acceptsWorldPointer(mouse))
    {
        const auto target = BulldozerTarget::pick(mouse, state.groupId());
        demolitionLabel = target.label();
        if (target.scenery)
            outline.push_back(target.scenery);
    }
    else if (editing && (state.canInspect() || state.isTransforming() || state.mode() == EditorMode::AssignToGroup))
    {
        if (selected)
            outline.push_back(selected);
        if (state.mode() == EditorMode::AssignToGroup && BuilderPicking::acceptsWorldPointer(mouse))
        {
            const auto* target = system->find(BuilderPicking::pickWorld(mouse).scenery);
            if (target && target->parent)
            {
                outline.push_back(target->parent);
                placementHint = u8"加入「" + system->find(target->parent)->name + u8"」";
            }
        }
    }
    const auto* def = preview.valid && state.isPlacing() ? system->findDefinition(definition) : nullptr;
    const auto owner = def ? destination(state, *system, preview.socketOwner, &preview.pose) : Destination{};
    const bool batch = def && hasStart && brush != Brush::Single && !free && !shift;
    if (!batch && owner.group && !state.inGroup())
        outline.push_back(owner.group);
    visuals->update(*system, outline);
    bool handles = editing && state.canInspect() && selected && system->canMove(selected);
    if (!handles)
        gizmo.cancel();
    else
        gizmo.updateButton(Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_LEFT));
    if (handles)
    {
        const auto anchor = gizmoAnchor(state, *system, visuals->selectionTop());
        handles = gizmo.layout(*g_GetCurrScene()->defaultCamera(), anchor, mouse);
    }
    visuals->updateGizmo(handles ? &gizmo : nullptr);
    auto previewStyle = [&](SceneryConflict conflict)
    {
        previewBlocked = conflict != SceneryConflict::None;
        if (previewBlocked)
        {
            placementHint = conflictHint(conflict);
            return SceneryPreview::Blocked;
        }
        return preview.socketOwner ? SceneryPreview::Snapped : SceneryPreview::Free;
    };
    if (gizmo.dragging())
    {
        const auto root = system->worldPose(state.groupId());
        const auto pose = root.compose(gizmo.preview(mouse, step, shift));
        const auto conflict = system->transformConflict(selected, pose, false);
        visuals->updatePreview(*system, nullptr, selected, pose, previewStyle(conflict));
        visuals->updateGrid({pose.position, root.yaw}, shift ? 0.f : step);
        return;
    }
    if (batch)
    {
        const auto root = system->worldPose(state.groupId());
        const auto poses = footprint(root, m_start, preview.pose, step, brush);
        // The start, grid and definition stay fixed while choosing the end.
        if (poses.empty())
            m_blockedCells.clear();
        else if (m_blockedCells.size() != poses.size() || m_batchRevision != system->revision() ||
                 m_batchEnd.distance(poses.back().position) > .0001f || def->trackKit)
        {
            m_blockedCells = system->blockedPlacements(*def, poses);
            m_batchEnd = poses.back().position;
            m_batchRevision = system->revision();
        }
        const auto skipped = std::count(m_blockedCells.begin(), m_blockedCells.end(), true);
        visuals->updateFootprint(*def, poses, preview.pose, m_blockedCells);
        visuals->updateGrid({}, 0);
        previewBlocked = poses.empty() || skipped > 0;
        placementHint = poses.empty() ? u8"超出 1024 件，请缩小范围" :
            u8"可放 " + std::to_string(poses.size() - skipped) + u8" 件";
        if (skipped)
            placementHint += u8" · 跳过 " + std::to_string(skipped) + u8" 件";
        return;
    }
    if (def && !state.inGroup())
    {
        if (owner.group)
            placementHint = u8"加入「" + system->find(owner.group)->name + u8"」";
        else if (owner.create)
            placementHint = def->stationPart() ? u8"新建车站" : u8"新建建筑";
        else
            placementHint = u8"世界散件";
    }
    if (preview.socketOwner)
        placementHint = placementHint.empty() ? u8"接口吸附" : u8"接口吸附 · " + placementHint;
    const int source = preview.valid && (state.isMoving() || state.isCopying()) ? selected : 0;
    SceneryConflict conflict = SceneryConflict::None;
    if (def)
        conflict = system->placementConflict(*def, preview.pose);
    else if (source)
        conflict = system->transformConflict(source, preview.pose, state.isCopying());
    const auto style = previewStyle(conflict);
    if (previewBlocked && preview.socketOwner)
        for (auto& marker : socketMarkers)
            marker.active = false;
    visuals->updatePreview(*system, def, source, preview.pose, style);
    const SceneryPose origin = system->worldPose(state.groupId());
    SceneryPose grid = preview.valid ? preview.pose : origin;
    grid.yaw = origin.yaw;
    const bool showGrid = preview.valid ? (!free && !shift && !preview.socketOwner) || state.mode() == EditorMode::GroupSetPivot
                                        : editing && state.mode() == EditorMode::GroupInspect;
    visuals->updateGrid(grid, showGrid ? step : 0.f);
}

int SceneryEditingController::stamp(const EditorState& state, ScenerySystem& system, SceneryPose pose, int socketOwner)
{
    const auto* def = system.findDefinition(definition);
    if (!state.isPlacing() || !def || (state.inGroup() && def->isTemplate()))
        return 0;
    if (system.placementConflict(*def, pose) != SceneryConflict::None)
        return 0;
    return placeChecked(state, system, *def, pose, socketOwner);
}

int SceneryEditingController::placeChecked(const EditorState& state, ScenerySystem& system, const SceneryDefinition& def,
                                          SceneryPose pose, int socketOwner)
{
    const auto owner = destination(state, system, socketOwner, &pose);
    if (def.trackKit && (!system.rail() || !system.rail()->planStationModule(def, pose, true)))
        return 0;
    const int id = system.place(def.id, owner.group, pose, material, tint);
    if (id && owner.create && !def.isTemplate())
    {
        const int group = system.createGroup(id);
        if (def.stationPart())
        {
            system.makeStation(group);
        }
    }
    if (id && def.stationPart() && system.rail())
        system.rail()->syncStations();
    return id;
}

void SceneryEditingController::drag(const EditorState& state, vec2 cursor)
{
    if (!drawing || !state.isPlacing())
        return;
    auto* world = GameWorld::shared();
    if (!world->scenery() || !world->getTerrainEditSystem() || !BuilderPicking::acceptsWorldPointer(cursor))
    {
        drawing = false;
        return;
    }
    preview = solve(state, *world->scenery(), *world->getTerrainEditSystem(), cursor);
    if (!preview.valid || shift || free || preview.socketOwner)
    {
        drawing = false;
        return;
    }
    if (m_lastStamp.distance(preview.pose.position) > step * .75f)
    {
        stamp(state, *world->scenery(), preview.pose);
        m_lastStamp = preview.pose.position;
    }
}

bool SceneryEditingController::click(EditorState& state, vec2 cursor)
{
    auto* world = GameWorld::shared();
    auto* system = world->scenery();
    const auto* terrain = world->getTerrainEditSystem();
    if (!system || !terrain || !BuilderPicking::acceptsWorldPointer(cursor))
        return false;
    if (state.mode() == EditorMode::AssignToGroup)
    {
        assign(state, *system, BuilderPicking::pickWorld(cursor).scenery);
        return true;
    }
    if (!state.isPlacing() && !state.isTransforming())
        return false;
    preview = solve(state, *system, *terrain, cursor);
    if (!preview.valid)
    {
        NotificationSystem::shared()->push(u8"请指向地面或当前建造平面", NotificationLevel::Warning);
        return true;
    }
    const auto pose = preview.pose;
    if (state.isTransforming())
    {
        if (!transformSelection(state, *system, pose.position, preview.socketOwner ? &pose : nullptr))
        {
            const auto conflict = system->transformConflict(selected, pose, state.isCopying());
            if (conflict == SceneryConflict::None)
                NotificationSystem::shared()->push(u8"检查外部连接或目标轨道冲突", NotificationLevel::Warning);
            return true;
        }
        state.clear();
        cancel();
    }
    else if (brush == Brush::Single || free || shift)
    {
        const int id = stamp(state, *system, pose, preview.socketOwner);
        const auto* def = system->findDefinition(definition);
        if (!id)
            return true;
        if (def->isTemplate())
        {
            selected = id;
            state.clear();
            cancel();
            return true;
        }
        drawing = def && !def->prop && !def->isTemplate() && (!def->groupStarter || state.inGroup() || !smartGrouping) && !free && !shift && !preview.socketOwner;
        m_lastStamp = pose.position;
    }
    else if (!hasStart)
    {
        const auto* def = system->findDefinition(definition);
        if (!def || system->placementConflict(*def, pose) != SceneryConflict::None)
            return true;
        hasStart = true;
        m_blockedCells.clear();
        m_start = pose;
    }
    else
    {
        const auto poses = footprint(system->worldPose(state.groupId()), m_start, pose, step, brush);
        if (poses.empty())
        {
            NotificationSystem::shared()->push(u8"最多 1024 件，请重选终点", NotificationLevel::Warning);
            return true;
        }
        const auto* def = system->findDefinition(definition);
        if (!def || def->isTemplate())
            return true;
        // Revalidate against the current world once, then apply in preview order.
        const auto blocked = system->blockedPlacements(*def, poses);
        size_t placed = 0;
        for (size_t i = 0; i < poses.size(); ++i)
            if (!blocked[i] && placeChecked(state, *system, *def, poses[i], 0))
                ++placed;
        if (placed < poses.size())
            NotificationSystem::shared()->push(u8"已放置 " + std::to_string(placed) + u8" 件，跳过 " +
                std::to_string(poses.size() - placed) + u8" 件");
        hasStart = false;
    }
    return true;
}
}
