#include "CubeGame/AvatarCamera.h"
#include "CubeGame/GameState.h"
#include "CubeGame/LayoutVegetation.h"
#include "CubeGame/LayoutWater.h"
#include "CubeGame/WorldStorage.h"
#include "Engine/Engine.h"
#include "CubeGame/Editor/VegetationEditingController.h"
#include "CubeGame/Editor/EditorController.h"
#include "CubeGame/UI/BuilderFeedback.h"
#include <set>
#include "CubeGame/Editor/BulldozerTarget.h"
#include "CubeGame/SceneryVisuals.h"
#include "Base/Node.h"
#include "CubeGame/Rail/RailSystem.h"
#include "3D/Terrain/GameMap.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "EngineSrc/Game/EditorCamera.h"
#include "EngineSrc/Scene/SceneMgr.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>

using namespace tzw;

namespace
{
void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void testBuilderFeedback()
{
    using Icon = BuilderFeedback::Icon;
    using Theme = BuilderFeedback::Theme;
    using Mode = VegetationEditingController::Mode;
    EditorController editor;
    auto& state = editor.state();
    auto tool = [&] { return BuilderFeedback::choose(editor); };
    editor.browse(BuilderPage::Terrain);
    require(tool().cursor == Icon::Arrow && !tool().action, "browsing should not arm a cursor");
    std::set<Icon> terrain;
    std::set<std::string> actions;
    for (int i = int(TerrainToolAction::RaiseSurface); i <= int(TerrainToolAction::RemoveWater); ++i)
    {
        state.setMode(EditorMode::EditTerrain);
        state.terrainAction = static_cast<TerrainToolAction>(i);
        const auto feedback = tool();
        require(feedback.cursor != Icon::Arrow && feedback.action && terrain.insert(feedback.cursor).second &&
                actions.insert(feedback.action).second, "terrain tools must be distinguishable");
    }
    state.setMode(EditorMode::PlaceVegetation);
    editor.vegetation().mode = Mode::Density;
    require(tool().cursor == Icon::Plant, "density brush missing");
    editor.vegetation().mode = Mode::Erase;
    require(tool().cursor == Icon::ErasePlants && tool().theme == Theme::Removal, "erase looked like planting");
    state.setMode(EditorMode::EditRailway);
    state.rail = {RailEditDomain::Track, RailTrackAction::AddTrack};
    require(tool().cursor == Icon::Track && tool().theme == Theme::Rail, "rail tool missing");
    state.rail.domain = RailEditDomain::Line;
    state.rail.lineAction = RailLineAction::AddControlPoint;
    require(tool().cursor == Icon::AddStop, "add inherited old rail cursor");
    state.rail.lineAction = RailLineAction::RemoveControlPoint;
    require(tool().cursor == Icon::RemoveStop && tool().theme == Theme::Line, "line removal looked like demolition");
    editor.toggleBulldozer();
    require(tool().cursor == Icon::Bulldozer, "world demolition cursor missing");
    editor.clearTool();
    require(!tool().action && tool().cursor == Icon::Arrow, "tool feedback survived cancellation");
    state.setMode(EditorMode::PlaceObject);
    require(tool().cursor == Icon::Arrow, "single placement obscured preview");
    editor.scenery().brush = SceneryEditingController::Brush::Row;
    require(tool().cursor == Icon::Row, "batch tool invisible");
    editor.scenery().shift = true;
    require(tool().cursor == Icon::Arrow, "free override advertised batch placement");
    state.setMode(EditorMode::MoveObject);
    require(tool().cursor == Icon::Arrow, "move should use preview and gizmo");
}

void testBuilderDispatch(ScenerySystem& system, int group, int child, int loose, int foreign)
{
    using Hit = BuilderPicking::WorldHit;
    EditorController editor;
    auto& state = editor.state();
    auto& edit = editor.scenery();
    require(state.canInspect() && editor.page() == BuilderPage::None, "builder did not start idle");
    editor.inspectHit(Hit{loose}, &system);
    for (auto page : {BuilderPage::Terrain, BuilderPage::Vegetation, BuilderPage::Build,
                      BuilderPage::Rail, BuilderPage::Tools})
    {
        editor.browse(page);
        require(editor.page() == page && state.canInspect() && edit.selected == loose,
                "a category activated a tool or cleared the inspection");
        editor.browse(page);
        require(editor.page() == BuilderPage::None && state.canInspect(), "category didn't collapse");
    }
    editor.browse(BuilderPage::Build);
    for (auto category : {SceneryCategory::Structure, SceneryCategory::Decoration, SceneryCategory::Prefab})
    {
        editor.browseCategory(category);
        require(editor.category() == category && state.canInspect() && edit.selected == loose,
                "browsing the catalogue changed the inspection");
    }
    Hit rail;
    rail.railObject = RailInspectTarget::track(6);
    editor.inspectHit(rail, &system);
    require(!edit.selected && state.canInspect(), "switching to rail required a second click");
    editor.inspectHit(Hit{child}, &system);
    require(edit.selected == group && !state.groupId(), "single click didn't inspect the building");
    editor.browse(BuilderPage::Rail);
    editor.inspectHit(Hit{child}, &system);
    require(editor.page() == BuilderPage::None, "rail tools remained accessible after entering a group");
    require(state.groupId() == group && !edit.selected, "double click didn't enter the building");
    editor.inspectHit(Hit{child}, &system);
    require(edit.selected == child, "group inspection didn't select a single part");
    editor.browse(BuilderPage::Build);
    require(editor.category() == SceneryCategory::Basic, "prefab tab survived entering a group");
    editor.browseCategory(SceneryCategory::Structure);
    editor.browseCategory(SceneryCategory::Prefab);
    require(editor.category() == SceneryCategory::Structure, "nested prefab was offered");
    const auto size = system.nodes().size();
    require(!editor.sampleScenery(system, foreign) && !editor.sampleScenery(system, group) &&
            state.canInspect() && edit.selected == child, "sampling bypassed the current group");
    require(editor.sampleScenery(system, child) && state.mode() == EditorMode::GroupPlaceObject &&
            state.groupId() == group && !edit.selected && editor.page() == BuilderPage::Build &&
            editor.category() == SceneryCategory::Basic && edit.definition == "cube" &&
            edit.material == 2 && edit.tint == 3 && std::abs(edit.yaw - 90.f) < .001f &&
            system.nodes().size() == size, "placing the same part must use its appearance and local orientation");
    require(editor.cancelPreview(true) && state.mode() == EditorMode::GroupInspect, "sampling left the group");
    editor.browseCategory(SceneryCategory::Structure);
    edit.choose(state, "wall");
    require(!editor.cancelPreview(false) && state.isPlacing(), "cancelled without a preview");
    require(editor.cancelPreview(true) && state.mode() == EditorMode::GroupInspect && state.groupId() == group &&
            editor.page() == BuilderPage::Build && editor.category() == SceneryCategory::Structure &&
            !editor.cancelPreview(true), "second right click should not close the group or the palette");
    edit.choose(state, "wall");
    editor.browseCategory(SceneryCategory::Basic);
    require(state.canInspect(), "tab left hidden placement active");
    editor.beginTool();
    edit.choose(state, "cube");
    edit.step = .25f;
    edit.yaw = 90;
    edit.brush = SceneryEditingController::Brush::Row;
    edit.hasStart = true;
    edit.drawing = true;
    editor.toggleBulldozer();
    require(state.mode() == EditorMode::GroupRemovePart && !state.canInspect() && state.groupId() == group && !edit.drawing,
            "bulldozer left the group or continued a stroke");
    require(!editor.cancelPreview(true) && state.isRemoving(), "demolition highlight treated as placement");
    Hit plant;
    plant.plant = {PlantKind::Tree, 0};
    for (const auto hit : {Hit{foreign}, Hit{loose}, rail, plant, Hit{}})
    {
        const auto blocked = BulldozerTarget::resolve(hit, &system, state.groupId());
        require(!blocked.scenery && !blocked.railObject.isValid() && blocked.plant.index < 0 &&
                !blocked.part && blocked.label().empty(), "group bulldozer leaked a foreign target");
        editor.inspectHit(hit, &system);
        require(state.groupId() == group && !edit.selected, "bulldozer fell through to inspection");
    }
    require(BuilderFeedback::choose(editor).cursor == BuilderFeedback::Icon::RemovePart,
            "group demolition looked like world demolition");
    require(BulldozerTarget::resolve(Hit{child}, &system, group).scenery == child &&
            BulldozerTarget::resolve(Hit{child}, &system, 0).scenery == group &&
            BulldozerTarget::resolve(Hit{loose}, &system, 0).scenery == loose, "wrong demolition scope");
    editor.toggleBulldozer();
    require(state.mode() == EditorMode::GroupInspect && state.groupId() == group &&
            !edit.hasStart && edit.step == .25f && edit.yaw == 90, "bulldozer resumed a stale tool");
    editor.browse(BuilderPage::Build);
    for (auto page : {BuilderPage::Rail, BuilderPage::Terrain, BuilderPage::Vegetation})
    {
        editor.browse(page);
        require(state.groupId() == group && editor.page() == BuilderPage::Build, "illegal group page opened");
    }
    editor.inspectHit(Hit{child}, &system);
    for (auto hit : {rail, plant, Hit{loose}, Hit{foreign}})
    {
        editor.inspectHit(hit, &system);
        require(edit.selected == child && state.groupId() == group, "foreign inspection cleared the selection");
    }
    editor.inspectHit({}, &system);
    require(!edit.selected && state.groupId() == group, "empty click must stay inside the group");
    editor.terrain().selectAction(state, TerrainToolAction::Smooth);
    editor.rail().setRailState(state, {RailEditDomain::Track, RailTrackAction::AddTrack});
    require(state.mode() == EditorMode::GroupInspect && !state.isRailActive() && !state.isTerrainActive() &&
            !state.setMode(EditorMode::PlaceVegetation) && !state.setMode(EditorMode::AssignToGroup) &&
            !state.setMode(EditorMode::Bulldozer), "world tool entered group mode");
    editor.toggleBulldozer();
    edit.leave(state, system);
    require(state.mode() == EditorMode::None && !state.groupId() && edit.selected == group &&
            !state.setMode(EditorMode::GroupRemovePart), "group demolition leaked into world");
    editor.terrain().selectAction(state, TerrainToolAction::Smooth);
    editor.toggleBulldozer();
    editor.toggleBulldozer();
    require(state.mode() == EditorMode::None && !state.isTerrainActive(), "terrain unexpectedly resumed");
    state.setMode(EditorMode::AssignToGroup);
    edit.selected = loose;
    editor.toggleBulldozer();
    require(state.mode() == EditorMode::Bulldozer && !edit.selected, "assignment leaked through bulldozer");
    editor.closeTools();
    require(state.canInspect() && !state.groupId() && editor.page() == BuilderPage::None, "idle reset failed");
    for (auto mode : {EditorMode::PlaceObject, EditorMode::MoveObject, EditorMode::DuplicateObject,
                      EditorMode::PlaceVegetation, EditorMode::EditTerrain})
    {
        state.setMode(mode);
        if (mode == EditorMode::EditTerrain)
            state.terrainAction = TerrainToolAction::Flatten;
        require(editor.cancelPreview(true) && state.mode() == EditorMode::None, "brush or placement didn't end");
    }
    for (auto mode : {EditorMode::SampleObject, EditorMode::Bulldozer, EditorMode::None})
    {
        state.setMode(mode);
        require(!editor.cancelPreview(true) && state.mode() == mode, "right click acted as global escape");
    }
    state.setMode(EditorMode::AssignToGroup);
    edit.selected = loose;
    require(editor.cancelPreview(false) && edit.selected == loose && state.canInspect(), "assignment cancel lost source");
    editor.rail().setRailState(state, {RailEditDomain::Track, RailTrackAction::AddTrack});
    require(editor.cancelPreview(true) && state.canInspect() && !state.rail.isActive(), "laying track needs two clicks");
    for (auto point : {RailPointAction::AddStation, RailPointAction::AddRoutePoint})
    {
        editor.rail().setRailState(state, {RailEditDomain::Point, RailTrackAction::None, point});
        require(editor.cancelPreview(true) && state.canInspect(), "point placement remained active");
    }
    editor.rail().setRailState(state, {RailEditDomain::Line});
    require(!editor.cancelPreview(true) && state.isRailActive(), "right click closed rail management");
}

void testOwnership(const rapidjson::Value& catalog)
{
    ScenerySystem system;
    require(system.loadCatalog(catalog), "ownership test catalog failed");
    EditorState state;
    SceneryEditingController edit;
    const auto* floor = system.findDefinition("foundation");
    const auto* wall = system.findDefinition("wall");
    require(floor && floor->groupStarter && wall && !wall->groupStarter &&
            floor->sockets.at(0).matches(wall->sockets.at(0)) &&
            !floor->sockets[0].matches(floor->sockets[1]), "invalid starter or socket pairing");

    const SceneryPose origin{{5,3,8}, 37};
    edit.choose(state, "foundation");
    const int base = edit.stamp(state, system, origin);
    const int group = system.find(base)->parent;
    require(group && system.childCount(group) == 1 && state.mode() == EditorMode::PlaceObject &&
            !state.groupId(), "auto group changed editing mode");
    const auto attach = [&](int index)
    {
        return edit.joinSockets(origin.compose(floor->sockets.at(index).pose), wall->sockets[0].pose);
    };
    edit.choose(state, "wall");
    const int side = edit.stamp(state, system, attach(0), base);
    require(system.find(side)->parent == group && system.childCount(group) == 2 && !state.inGroup(),
            "socket failed to join the owner's group");
    edit.shift = true;
    const int adjacent = edit.stamp(state, system, attach(1));
    edit.shift = false;
    require(!system.find(adjacent)->parent, "free placement inherited a grid neighbour");
    edit.smartGrouping = false;
    const int independent = edit.stamp(state, system, attach(2), base);
    require(!system.find(independent)->parent, "independent mode inherited a socket owner");
    edit.choose(state, "deck");
    const int deck = edit.stamp(state, system, {{20,0,0}});
    require(!system.find(deck)->parent, "independent starter created a group");
    edit.smartGrouping = true;
    const int next = edit.stamp(state, system, {{22.4f,0,0}}, deck);
    const int platform = system.find(next)->parent;
    const int last = edit.stamp(state, system, {{24.8f,0,0}}, next);
    require(platform && !system.find(deck)->parent && system.find(last)->parent == platform,
            "starter changed an existing loose part or split a connected group");

    const SceneryPose original = system.worldPose(independent);
    auto unchanged = [&]
    {
        auto p = system.worldPose(independent);
        return p.position.distance(original.position) < .0001f && std::abs(p.yaw - original.yaw) < .0001f;
    };
    edit.selected = independent;
    state.setMode(EditorMode::AssignToGroup);
    require(!edit.assign(state, system, adjacent) && edit.selected == independent &&
            state.mode() == EditorMode::AssignToGroup, "loose target accepted in assignment");
    require(edit.assign(state, system, side) && state.mode() == EditorMode::None &&
            system.find(independent)->parent == group && unchanged(), "manual join changed world pose");
    require(!system.joinGroup(group, platform) && !system.joinGroup(independent, platform) &&
            !system.detach(independent, platform), "membership guard bypassed");
    require(system.detach(independent, group) && !system.find(independent)->parent && unchanged(),
            "detach changed world pose");
    require(system.remove(base) && system.find(group) && system.find(side)->parent == group,
            "starter removal destroyed a populated group");
    require(edit.enter(state, system, group), "cannot reenter after removing starter");
    edit.choose(state, "deck");
    const int cross = edit.stamp(state, system, {{27.2f,0,0}}, last);
    require(system.find(cross)->parent == group, "cross-group socket stole a member");
    edit.choose(state, "stationShell");
    require(!edit.stamp(state, system, {}), "template nested in a group");
    state.setMode(EditorMode::GroupRemovePart);
    require(!edit.removeMember(state, system, last, false) && system.find(last) &&
            edit.removeMember(state, system, side, false) && state.inGroup() &&
            edit.removeMember(state, system, cross, false) && !system.find(group) &&
            state.mode() == EditorMode::None && !edit.selected, "member removal escaped scope or left an empty group");
    rapidjson::Document save;
    system.serialize(save, save.GetAllocator());
    for (const auto& item : save.GetArray())
        require(item["Id"].GetInt() != group, "temporary empty group persisted");
    edit.leave(state, system);
    require(!edit.selected && !system.find(group) && state.mode() == EditorMode::None,
            "empty group survived editor exit");
}

void testGridGrouping(const rapidjson::Value& catalog)
{
    ScenerySystem scene;
    require(scene.loadCatalog(catalog), "grid grouping catalog");
    EditorState state;
    SceneryEditingController edit;
    edit.choose(state, "floor");
    require(!scene.find(edit.stamp(state, scene, {{-12,0,0}}))->parent, "ordinary floor created a group");
    edit.choose(state, "foundation");
    const int base = edit.stamp(state, scene, {});
    const int group = scene.find(base)->parent;
    edit.choose(state, "cube");
    auto parent = [&](vec3 point, float yaw = 0)
    {
        const SceneryPose pose{point, yaw};
        return edit.destination(state, scene, 0, &pose).group;
    };
    require(group && parent({1.5f,0,0}) == group && parent({0,.25f,0}, 90) == group &&
            parent({1.25f,0,0}) == group, "side or stacked seams missed");
    require(!parent({1.5f,0,1.5f}) && !parent({1.25f,0,1.25f}) && !parent({0,1,0}) &&
            !parent({2,0,0}) && !parent({1.25f,0,0}, 45), "grid picked a distant or diagonal neighbour");
    edit.free = true;
    require(!parent({1.25f,0,0}), "free placement joined adjacent group");
    edit.free = false;
    edit.smartGrouping = false;
    require(!parent({1.25f,0,0}), "independent grid placement joined adjacent group");
    edit.smartGrouping = true;
    const int part = edit.stamp(state, scene, {{0,.25f,0}});
    require(scene.find(part)->parent == group, "grid preview and placement disagree");
    const int second = scene.createGroup(scene.place("foundation", 0, {{3,0,0}}));
    require(!parent({1.5f,0,0}) && parent({1.75f,0,0}) == second, "ambiguous contact selected a group");
    const SceneryPose rotated{{5,0,8},37};
    const int third = scene.createGroup(scene.place("foundationWide", 0, rotated));
    require(parent(rotated.transform({2.25f,0,0}),127) == third, "rotated group used world-aligned extents");
    state.clear();
    const int single = scene.resolveTarget(base, 0);
    require(single == group && scene.remove(part) && edit.enter(state, scene, group) &&
            edit.removeMember(state, scene, base, true) && !scene.find(group) && !state.inGroup() &&
            !scene.find(base)->parent, "last detach lost the loose part or left an empty group");
    edit.choose(state, "sidePlatform");
    const int station = scene.find(edit.stamp(state, scene, {{20,0,0}}))->parent;
    edit.choose(state, "stationSign");
    const int sign = edit.stamp(state, scene, {{24,0,0}});
    require(scene.find(sign)->parent == station && !scene.nearbyStation({{28,0,0}}),
            "station decoration extended the station's reach");
}

void testPlacementConflicts(const rapidjson::Value& catalog)
{
    ScenerySystem scene;
    require(scene.loadCatalog(catalog), "placement catalog");
    EditorState state;
    SceneryEditingController edit;
    edit.choose(state, "cube");
    const SceneryPose origin{{4,2,-3},37};
    const int cube = edit.stamp(state, scene, origin);
    const auto revision = scene.revision();
    auto offset = [&](vec3 p) { return origin.compose({p,0}); };
    require(cube && !edit.stamp(state, scene, origin) && !edit.stamp(state, scene, offset({.49f,0,0})) &&
            !edit.stamp(state, scene, {origin.position,82}) && scene.revision() == revision,
            "overlap or rotated duplicate changed the world");
    require(edit.stamp(state, scene, offset({.5f,0,0})) && edit.stamp(state, scene, offset({0,.5f,0})),
            "touching or stacking a rotated cube was blocked");
    edit.choose(state, "slab");
    require(!edit.stamp(state, scene, offset({0,.2f,0})), "contained smaller part accepted");
    const auto& block = *scene.findDefinition("cube");
    const auto cells = edit.footprint(origin, offset({-1,0,0}), origin, .25f, SceneryEditingController::Brush::Row);
    require(scene.blockedPlacements(block, cells) == std::vector<bool>({false,true,false,true,true}),
            "row preview missed world or earlier row occupancy");
    edit.selected = cube;
    state.setMode(EditorMode::MoveObject);
    require(scene.transformConflict(cube, origin, false) == SceneryConflict::None &&
            !edit.transformSelection(state, scene, offset({.5f,0,0}).position) &&
            scene.worldPose(cube).position.distance(origin.position) < .001f, "move ignored neighbour or hit itself");
    state.setMode(EditorMode::DuplicateObject);
    require(!edit.transformSelection(state, scene, origin.position) && edit.selected == cube,
            "copy ignored its source");

    const int shell = scene.place("stationShell", 0, {});
    require(scene.transformConflict(shell, {}, false) == SceneryConflict::None &&
            scene.transformConflict(shell, {}, true) == SceneryConflict::Overlap &&
            scene.placementConflict(block, {{0,.125f,0}}) == SceneryConflict::None &&
            scene.placementConflict(block, {{1,.125f,0}}) == SceneryConflict::Overlap,
            "group shell treated as solid or ignored a member");
    edit.choose(state, "stationShell");
    require(!edit.stamp(state, scene, {}) && !edit.stamp(state, scene, origin),
            "prefab preview missed a collision with a leaf");
    scene.place("column", 0, {{10,0,0}});
    scene.place("wedge", 0, {{15,0,0}});
    require(scene.placementConflict(block, {{10.44f,0,.44f}}) == SceneryConflict::None &&
            scene.placementConflict(block, {{10.40f,0,.40f}}) == SceneryConflict::Overlap &&
            scene.placementConflict(block, {{15,.3f,-.25f}}) == SceneryConflict::None &&
            scene.placementConflict(block, {{15,.2f,-.25f}}) == SceneryConflict::Overlap,
            "column corners or sloped face treated as a solid box");
    scene.place("wall", 0, {{20,0,0}});
    edit.choose(state, "wall");
    require(!edit.stamp(state, scene, {{20,0,0},90}) && edit.stamp(state, scene, {{21,0,1},90}),
            "wall crossing and intentional corner not distinguished");
}

void testSceneryUnload()
{
    Node world;
    auto* other = new Node();
    world.addChild(other, false);
    {
        SceneryVisuals visuals(&world);
        require(world.getChildrenAmount() == 2, "scenery root missing");
    }
    require(world.getChildrenAmount() == 1 && world.getChildByIndex(0) == other,
            "unloading scenery left a dangling root or removed another system");
}

void testDenseScenery(const rapidjson::Value& data)
{
    ScenerySystem system;
    require(system.loadCatalog(data), "dense layout catalog failed");
    const SceneryPose origin{{1,0,-1}, 42};
    const int wedge = system.place("wedge", 0, origin);
    const int column = system.place("column", 0, {{-2,0,1},0});
    auto hit = [&](vec3 eye, vec3 direction, float& limit) { return system.pick(Ray(eye, direction), limit); };
    float limit = 10;
    require(hit(origin.transform({0,2,-.15f}), {0,-1,0}, limit) == wedge && std::abs(limit - 1.9f) < .001f,
            "rotated wedge was picked on its bounding box");
    limit = 10;
    require(hit({-1.78f,2,1.22f}, {0,-1,0}, limit) == 0, "cylinder corner occluded a ray");
    require(hit({-1.85f,.4f,2}, {0,0,-1}, limit) == column && std::abs(limit - .8f) < .001f,
            "cylinder side intersection is inaccurate");

    for (int i = 0; i < 4096; ++i)
        system.place(i % 2 ? "cube" : "floor", 0, {{20.f + (i % 64) * 2.5f,0,20.f + (i / 64) * 2.5f},0});
    int shell = system.place("stationShell", 0, {{0,0,8},0});
    const int upper = system.duplicate(shell, {0,3,0});
    limit = 30;
    const Ray sight({0,20,8}, {0,-1,0});
    require(system.resolveTarget(system.pick(sight, limit), 0) == upper && system.childCount(upper) == 9,
            "stacked building did not select the nearest complete copy");
    limit = 30;
    require(system.resolveTarget(system.pick(sight, limit, upper), 0) == shell, "ignoring upper copy lost lower shell");

    const auto& a = system.findDefinition("picket")->sockets[1];
    const auto& b = system.findDefinition("short")->sockets[0];
    const int owner = system.place("picket", 0, origin);
    const auto target = origin.compose(a.pose);
    require(!system.socketOccupied(owner, a, target.position), "free socket reported occupied in a dense scene");
    const auto attached = SceneryEditingController::joinSockets(target, b.pose);
    const int moved = system.place("short", 0, attached);
    Engine::shared()->onFramebufferResize(1024, 768);
    std::unique_ptr<Camera> camera(Camera::CreatePerspective(60,1024,768,.01f,350));
    camera->setOffsetPixel(0,0);
    camera->setPos(target.position + vec3(0,8,5));
    camera->setRotateE(-58,0,0);
    TerrainEditSystem terrain;
    SceneryEditingController editor;
    const auto cursor = camera->worldToScreen(target.position).xy();
    const auto& shortFence = *system.findDefinition("short");
    auto& markers = editor.socketMarkers;
    const auto snapped = editor.snapSocket(system, terrain, *camera, cursor, shortFence, attached.yaw, moved, &markers);
    require(!markers.empty() && markers[0].active && (markers[0].screen - cursor).length() < .01f,
            "active marker and actual snap disagree");
    editor.snapSocket(system, terrain, *camera, cursor + vec2(36,0), shortFence, attached.yaw, moved, &markers);
    require(std::any_of(markers.begin(), markers.end(), [&](const auto& marker)
            { return !marker.active && (marker.screen - cursor).length() < .01f; }), "nearby socket was hidden");
    editor.snapSocket(system, terrain, *camera, cursor, shortFence, attached.yaw, 0, &markers);
    require(std::none_of(markers.begin(), markers.end(), [&](const auto& marker)
            { return (marker.screen - cursor).length() < .01f; }), "occupied socket was marked available");
    editor.cancel();
    require(markers.empty(), "stale socket markers");
    require(snapped.valid && snapped.socketOwner == owner && snapped.pose.position.distance(attached.position) < .001f,
            "camera socket search missed the correct endpoint among dense objects");
    require(system.socketOccupied(owner, a, target.position) && !system.socketOccupied(owner, a, target.position, moved) &&
            !system.find(moved)->parent, "moving a piece changed its attachment availability or parent");
}

void testHandles(EditorCamera& camera, vec3 pivot)
{
    Engine::shared()->onFramebufferResize(1024, 768);
    const auto file = std::filesystem::path(__FILE__).parent_path().parent_path() / "Asset/Blocks/Scenery.json";
    std::ifstream stream(file);
    std::string json((std::istreambuf_iterator<char>(stream)), {});
    rapidjson::Document data;
    data.Parse(json.c_str());
    ScenerySystem system;
    require(system.loadCatalog(data), "gizmo catalog failed");
    const int shell = system.place("stationShell", 0, {pivot,0});
    const int bench = system.place("bench", shell, {pivot + vec3(1,0,0),0});
    // Rest on the shell floor, leaving the loose cube clear of the rotating group.
    const vec3 onFloor = pivot + vec3(-.5f,.125f,.5f);
    const int loose = system.place("cube", 0, {onFloor,0});
    const float size = 2.f * camera.focusDistance() * std::tan(camera.getFov() * .008726646f) * 92.f / 768.f;
    auto screen = [&](float x, float z)
    {
        return camera.worldToScreen(pivot + vec3(x,.12f,z) * size).xy();
    };
    const vec2 begin = screen(.509117f,.509117f), end = screen(.509117f,-.509117f);
    SceneryGizmo gizmo;
    const auto before = system.revision();
    require(gizmo.layout(camera, {pivot,0}, begin) && gizmo.begin(*system.find(shell), begin), "ring not selectable");
    require(std::abs(gizmo.preview(end,.5f,false).yaw - 90) < .01f, "rotation preview missed quadrant");
    rapidjson::Document snapshot;
    system.serialize(snapshot, snapshot.GetAllocator());
    gizmo.cancel();
    require(!gizmo.commit(system, shell, end, .5f, false) && system.revision() == before &&
            system.worldPose(shell).yaw == 0 && snapshot[0]["Yaw"].GetFloat() == 0, "cancelled rotation persisted");
    require(gizmo.layout(camera, {pivot,0}, begin) && gizmo.begin(*system.find(shell), begin), "could not retry drag");
    gizmo.updateButton(true);
    gizmo.updateButton(false);
    require(gizmo.commit(system, shell, end, .5f, false), "release frame discarded the pending group rotation");
    require(system.worldPose(bench).position.distance(pivot + vec3(0,0,-1)) < .001f &&
            system.worldPose(loose).position.distance(onFloor) < .001f, "rotation scope was wrong");

    const vec2 arrow = screen(.95f,0);
    const int obstacle = system.place("half", 0, {onFloor + vec3(.5f,0,0),0});
    require(gizmo.layout(camera, {pivot,0}, arrow) && gizmo.begin(*system.find(loose), arrow) &&
            !gizmo.commit(system, loose, screen(.95f + .64f/size,0), .5f, false) &&
            system.worldPose(loose).position.distance(onFloor) < .001f && system.remove(obstacle),
            "blocked gizmo drag committed a colliding pose");
    require(gizmo.layout(camera, {pivot,0}, arrow) && gizmo.begin(*system.find(loose), arrow) &&
            gizmo.commit(system, loose, screen(.95f + .64f/size,0), .5f, false) &&
            system.worldPose(loose).position.distance(onFloor + vec3(.5f,0,0)) < .001f, "axis drag missed the grid");
    const auto adjusted = SceneryGizmo::offset(system.find(bench)->local, SceneryGizmo::X, .226f, .5f, true);
    require(system.setPose(bench,adjusted), "fine adjustment failed");
    system.serialize(snapshot, snapshot.GetAllocator());
    ScenerySystem restored;
    require(restored.loadCatalog(data) && restored.unserialize(snapshot) && restored.find(bench)->parent == shell &&
            restored.worldPose(bench).position.distance(pivot + vec3(0,0,-1.23f)) < .001f &&
            restored.worldPose(bench).yaw == 90 && restored.worldPose(shell).position.distance(pivot) < .001f,
            "local-axis adjustment altered the parent or was lost on load");
}

void testRailLabelLayout()
{
    const vec2 viewport(1024, 768);
    std::vector<GUILayoutRect> occupied{{{10, 350}, {278, 408}}};
    vec2 offset;
    for (const vec2 anchor : {vec2(450,380), vec2(510,390), vec2(570,380), vec2(2,20), vec2(1017,754)})
    {
        require(RailLabelLayout::place(anchor, {114, 66}, viewport, occupied, offset), "lost visible rail label");
        const auto& item = occupied.back();
        require(item.origin.x >= 0 && item.origin.y >= 0 && item.origin.x + item.size.x <= viewport.x &&
                item.origin.y + item.size.y <= viewport.y, "rail controls clipped");
        for (size_t i = 0; i + 1 < occupied.size(); ++i)
        {
            const auto& r = occupied[i];
            require(item.origin.x >= r.origin.x + r.size.x || item.origin.y >= r.origin.y + r.size.y ||
                    item.origin.x + item.size.x <= r.origin.x || item.origin.y + item.size.y <= r.origin.y,
                    "rail controls overlap");
        }
    }
    RailLabelPosition label{{}, offset, 2};
    require(label.row(1).y == label.action(1).y && label.action(1).y - label.action(0).y > 28 &&
            label.action(0).x - label.row(0).x > 28, "rail visit buttons ambiguous");
    occupied = {{{378,350}, {114,66}}};
    require(RailLabelLayout::place({529,368}, {68,36}, viewport, occupied, offset) &&
            offset.y == 0 && offset.x > 0, "nearby visit shifted the waypoint over the track");
    occupied = {{{434,355}, {114,66}}, {{556,355}, {114,36}}, {{495,440}, {68,36}}};
    require(RailLabelLayout::place({529,373}, {68,36}, viewport, occupied, offset) &&
            (offset.y > 0 || offset.y <= -80), "crowded waypoint obscured the train");
    occupied = {{{0,0}, viewport}};
    require(!RailLabelLayout::place({512,384}, {68,36}, viewport, occupied, offset) &&
            !RailLabelLayout::place({-1,10}, {68,36}, viewport, occupied, offset),
            "unreachable rail control kept a hit target");
}

void testManualSaves()
{
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("CubeManual-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::string name = u8"山谷小站";
    const fs::path active = dir / "Save" / fs::u8path(name);
    const fs::path backup = dir / "Backup" / fs::u8path(name);
    int seed = 1;
    auto write = [&](const fs::path& path)
    {
        std::ofstream(path / "player.json") << R"({"PlayerPos":[0,1,2],"PlayerRot":[0,0,0,1]})";
        std::ofstream(path / "StaticObj.json") << R"({"Scenery":[],"Water":[],"Vegetation":{}})";
        std::ofstream(path / "Rail.json") << "{}";
        std::ofstream(path / "Terrain.json") << "{}";
        std::ofstream(path / "TerrainPages.bin") << "pages";
        std::ofstream(path / "meta.json") << R"({"GameMode":1,"TerrainProceduralType":0,"WorldName":")"
                                           << name << R"(","ProceduralSeed":)" << seed << "}";
        return true;
    };
    WorldStorage::Snapshot snapshot;
    auto hasSeed = [&](const fs::path& path, int expected)
    {
        return snapshot.unserialize(path, name) && snapshot.meta["ProceduralSeed"].GetInt() == expected;
    };
    require(!WorldStorage::serializeManual(dir, "../invalid", write), "unsafe world path accepted");
    require(WorldStorage::serializeManual(dir, name, write) && hasSeed(active, 1) && !fs::exists(backup),
            "initial manual save failed");
    seed = 2;
    require(WorldStorage::serializeManual(dir, name, write) && hasSeed(active, 2) && hasSeed(backup, 1),
            "manual save did not keep the previous world");
    for (bool finished : {false, true})
    {
        require(!WorldStorage::serializeManual(dir, name, [finished](const fs::path& path)
        {
            std::ofstream(path / "player.json") << "{";
            if (finished)
                std::ofstream(path / "meta.json") << "{}";
            return finished;
        }), "incomplete manual save accepted");
        require(hasSeed(active, 2) && hasSeed(backup, 1), "failed write replaced a valid world");
    }
    seed = 3;
    require(WorldStorage::serializeManual(dir, name, write) && hasSeed(active, 3) && hasSeed(backup, 2),
            "manual backup did not rotate");
    require(!snapshot.unserialize(active, "Other"), "metadata could redirect saves into a different world");
    std::ofstream(active / "player.json") << R"({"PlayerPos":[0],"PlayerRot":false})";
    require(!snapshot.unserialize(active, name), "bad camera data accepted");
    std::ofstream(active / "player.json") << "{";
    require(!snapshot.unserialize(active, name) && hasSeed(backup, 2), "invalid JSON prevented recovery");
    fs::remove(active / "meta.json");
    require(!snapshot.unserialize(active, name), "missing metadata accepted");
    fs::remove_all(active);
    require(!WorldStorage::canCreate(dir, name) && hasSeed(backup, 2), "backup-only world could be overwritten");
    fs::remove_all(dir);
}

void testAutoSlots()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("CubeAuto-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(!WorldStorage::validName("..") && !WorldStorage::validName("a/b") && WorldStorage::validName(u8"小镇"),
            "invalid autosave path handling");
    require(WorldStorage::canCreate(dir, "World"), "fresh world rejected");
    for (const char* folder : {"Save", "AutoSave", "Backup"})
    {
        fs::create_directories(dir / folder / "World");
        require(!WorldStorage::canCreate(dir, "World") && WorldStorage::canCreate(dir, "World2"),
                "new world could replace a previous save");
        fs::remove(dir / folder / "World");
        fs::remove(dir / folder);
    }
    const auto a = WorldStorage::next(dir);
    fs::create_directories(a);
    std::ofstream(a / "meta.json") << "{}";
    const auto b = WorldStorage::next(dir);
    fs::create_directories(b);
    std::ofstream(b / "StaticObj.json") << "{}";
    require(a != b && WorldStorage::latest(dir) == a, "partial autosave replaced the last complete world");
    std::ofstream(b / "meta.json") << "{}";
    fs::last_write_time(a / "meta.json", fs::last_write_time(b / "meta.json") - std::chrono::seconds(1));
    require(WorldStorage::latest(dir) == b && WorldStorage::next(dir) == a, "autosave slots did not alternate");
    fs::remove(b / "StaticObj.json");
    fs::remove(b / "meta.json");
    fs::remove(a / "meta.json");
    fs::remove(b);
    fs::remove(a);
    fs::remove(dir);
}

void testStationKits(const rapidjson::Document& data)
{
    ScenerySystem scene;
    RailSystem rail;
    require(scene.loadCatalog(data),"kit catalog");
    rail.bindScenery(&scene);
    auto& net = rail.network();
    auto& stations = rail.stationManager();
    SceneryEditingController edit;
    EditorState state;
    edit.choose(state,"islandTrack");
    const int a = net.createNode({-5,0,-1.6f}), b = net.createNode({0,0,-1.6f});
    const int initial = net.createSegment(a,b);
    const int first = edit.stamp(state,scene,{});
    require(first && net.segments().size()==3 && net.segment(initial),"kit failed to fill missing half only");
    const int group = scene.find(first)->parent;
    auto* station = stations.forGroup(group);
    require(station && station->platforms.size()==2,"island must give two tracks");
    for (int id : station->platforms)
        require(std::abs(stations.platform(id)->length()-2.4f)<.02f,"shared segment not clipped to platform");
    require(!rail.removeStationTracks(group),"connected station removal broke through tracks");
    edit.choose(state,"sidePlatform");
    edit.smartGrouping = false;
    const int next = edit.stamp(state,scene,{{-2.4f,0,-3.2f}});
    const int adjacent = scene.createGroup(next);
    scene.makeStation(adjacent);
    rail.syncStations();
    const auto* adjacentStation = stations.forGroup(adjacent);
    require(adjacentStation && adjacentStation->platforms.size()==1 &&
        std::abs(stations.platform(adjacentStation->platforms[0])->length()-2.4f)<.02f,
        "adjacent stations on the same physical segment lost their boundaries");
    const int branch = net.createSegment(b,net.createNode({0,0,-8}));
    rail.syncStations();
    require(rail.canIncludeTrack(group,branch) && !rail.canIncludeTrack(group,initial) &&
            !rail.canIncludeTrack(group,InvalidRailSegmentId), "station hover accepted a claimed or missing rail");
    require(stations.forGroup(group)->platforms.size()==2 && rail.includeTrack(group,branch),"manual branch inclusion");
    require(!rail.canIncludeTrack(adjacent,branch) && !rail.includeTrack(adjacent,branch),
            "preview and commit disagreed on manual track ownership");
    EditorController editor;
    auto& stationState = editor.state();
    require(editor.scenery().enter(stationState, scene, group), "station editor unavailable");
    require(!BuilderFeedback::choose(editor).action, "group inspection inherited active tool");
    stationState.setMode(EditorMode::StationLayTrack);
    stationState.rail = {RailEditDomain::Track, RailTrackAction::AddTrack};
    const auto lay = BuilderFeedback::choose(editor);
    stationState.setMode(EditorMode::StationIncludeTrack);
    const auto include = BuilderFeedback::choose(editor);
    require(lay.theme == BuilderFeedback::Theme::Station && include.theme == lay.theme &&
            lay.cursor == BuilderFeedback::Icon::Track && include.cursor == BuilderFeedback::Icon::IncludeTrack,
            "station tools indistinguishable");
    const int manualId = stations.forGroup(group)->platforms.back();
    RailSplitResult split;
    require(net.splitSegment(branch,3,split),"split explicitly included branch");
    stations.splitManualTrack(branch,net,split);
    rail.syncStations();
    require(stations.platform(manualId)->spans.size()==2 && stations.platform(manualId)->manual,"manual branch split lost");
    const int spur = net.createSegment(split.nodeId,net.createNode({3,0,-5}));
    rail.syncStations();
    require(stations.platform(manualId)->spans.size()==2 && rail.trackImpact(spur).empty(),
        "manual ownership leaked into connected turnout");
    edit.smartGrouping = true;
    edit.choose(state,"betweenDecks");
    const int freeDeck = edit.stamp(state,scene,{{0,0,20}});
    const int freeGroup = scene.find(freeDeck)->parent;
    auto count = net.segments().size();
    require(rail.removeStationTracks(freeGroup) && net.segments().size()+1==count && !scene.find(freeGroup),
        "isolated station demolition did not preserve other tracks");
}

void testStationSnap(const rapidjson::Document& data)
{
    ScenerySystem scene;
    require(scene.loadCatalog(data),"station snap catalog");
    RailSystem rail;
    rail.bindScenery(&scene);
    auto& net = rail.network();
    auto& stations = rail.stationManager();
    const auto* platform = scene.findDefinition("sidePlatform");
    SceneryEditingController edit;
    EditorState state;
    edit.choose(state,platform->id);
    const int deck = edit.stamp(state,scene,{{0,0,0}});
    const int group = scene.find(deck)->parent;
    vec3 start(-1.12f,.02f,1.73f);
    require(scene.snapRailEnd(start,nullptr) && start.distance({-1.2f,0,1.6f}) < .001f,"guide missed endpoint");
    vec3 middle(.22f,.03f,1.42f);
    require(scene.snapRailEnd(middle,&start) && std::abs(middle.z-1.6f)<.001f,"guide missed middle");
    vec3 intersect(0,0,4), away(0,0,2.4f), above(0,.8f,1.6f), hit(0,0,1.7f);
    require(!scene.snapRailEnd(hit,&intersect) && !scene.snapRailEnd(away,nullptr) &&
        !scene.snapRailEnd(above,nullptr),"guide pulled across rails or levels");
    int a = net.createNode({-1.2f,0,1.6f}), b = net.createNode({1.2f,0,1.6f});
    int bend = net.createSegmentWithTangents(a,b,{2.4f,0,1},{2.4f,0,-1});
    rail.syncStations();
    SceneryPose nearby{{0,.05f,.14f},5};
    require(!rail.alignPlatform(*platform,nearby) && stations.forGroup(group)->platforms.empty(),
        "both ends fit but bowed midpoint occupied a platform");
    require(!rail.planStationModule(*scene.findDefinition("sideTrack"),{},false),"invalid combo bent collision");
    rail.deleteTrack(bend);
    a = net.createNode({-1.2f,0,1.85f});
    b = net.createNode({1.2f,0,1.85f});
    bend = net.createSegmentWithTangents(a,b,{2.4f,0,-1},{2.4f,0,1});
    rail.syncStations();
    require(stations.forGroup(group)->platforms.empty(),"tangent midpoint ignored diverging ends");
    rail.deleteTrack(bend);
    a = net.createNode({-5,0,1.6f});
    b = net.createNode({5,0,1.6f});
    net.createSegment(a,b);
    rail.syncStations();
    require(rail.alignPlatform(*platform,nearby) && nearby.position.distance({0,0,0}) < .16f &&
        std::abs(nearby.yaw)<.01f,"platform did not align to parallel track");
    SceneryPose crossed{{0,0,1.6f},90}, separated{{0,0,1}}, elevated{{0,.45f,0}};
    require(!rail.alignPlatform(*platform,crossed) && !rail.alignPlatform(*platform,separated) &&
        !rail.alignPlatform(*platform,elevated),"aggressive snap");
    const auto* station = stations.forGroup(group);
    require(station->platforms.size()==1 &&
        std::abs(stations.platform(station->platforms.front())->length()-2.4f)<.02f,"partial coverage length");
}

void testPlannedRailway(const rapidjson::Document& data)
{
    RailSystem rail;
    ScenerySystem scenery;
    require(scenery.loadCatalog(data),"catalog");
    rail.bindScenery(&scenery);
    auto& net = rail.network();
    auto& lines = rail.lineManager();
    auto& stations = rail.stationManager();
    auto& trains = rail.trainManager();
    int route = lines.createLine();
    lines.setSelectedLineId(route);
    auto* line = lines.line(route);
    SceneryEditingController edit;
    EditorState state;
    edit.choose(state,"sidePlatform");
    int groups[3], parts[3];
    for (int i = 0; i < 3; ++i)
    {
        int part = parts[i] = edit.stamp(state,scenery,{{float(20*i),0,0}});
        groups[i] = scenery.find(part)->parent;
        require(rail.addStationToSelectedLine(stations.forGroup(groups[i])->id),"could not plan unbuilt station");
    }
    require(!line->isUsable && line->invalidReason.find(u8"尚未接入")!=std::string::npos,"no rail should disable line");
    int id = trains.createTrain(0);
    auto* train = trains.train(id);
    require(trains.assignLine(id,route,lines),"cannot assign train to planned line");
    trains.update(2,lines,stations);
    require(!train->active && train->headDistance==0,"premature movement");
    int a = net.createNode({-5,0,1.6f}), b = net.createNode({25,0,1.6f});
    int c = net.createNode({35,0,1.6f}), d = net.createNode({45,0,1.6f});
    net.createSegment(a,b);
    net.createSegment(c,d);
    rail.syncStations();
    require(!line->isUsable && line->invalidReason.find(u8"不连通")!=std::string::npos &&
        line->invalidReason.find(stations.forGroup(groups[2])->name)!=std::string::npos,
        "third station is unreachable, whole train should wait");
    trains.update(1,lines,stations);
    require(!train->active && !train->headDistance,"train used partial path");
    int bridge = net.createSegment(b,c);
    rail.syncStations();
    trains.update(1,lines,stations);
    require(train->active && train->headDistance>0,"connection should automatically release waiting train");
    require(rail.deleteTrack(bridge) && !line->isUsable && !train->active,"cut route must immediately stop");
    const float stopped = train->headDistance;
    trains.setTrainRunning(id,false);
    net.createSegment(b,c);
    rail.syncStations();
    trains.update(1,lines,stations);
    require(line->isUsable && train->headDistance==stopped && !train->active,"manual stop was lost");
    trains.setTrainRunning(id,true);
    trains.update(8,lines,stations);
    require(train->isDwelling && train->dwellingPlatformId==line->controlPoints[1].resolvedPlatform,"missed middle station");
    trains.update(6,lines,stations);
    trains.update(10,lines,stations);
    require(train->isDwelling && train->dwellingPlatformId==line->controlPoints[2].resolvedPlatform,
        "terminal arrival lost on reversal");
    trains.updateWorldPoses(net,lines);
    require(train->pose.valid && train->pose.tangent.x<-.99f &&
        std::abs(train->pose.frontBogie.distance(train->pose.rearBogie)-RailChassis::Wheelbase)<.02f,
        "single-car geometry and reversal");
    train->carriageCount = 2;
    trains.updateWorldPoses(net,lines);
    require(train->carPoses.size()==3 && train->carPoses[0].rearCoupler.distance(train->carPoses[1].frontCoupler)<.01f &&
        train->carPoses[1].rearCoupler.distance(train->carPoses[2].frontCoupler)<.01f &&
        train->carPoses[0].position.distance(train->carPoses[1].position)>1.f,"consist spacing and coupling");

    // Losing a station preserves the stop on every line, even after a save and a same-name rebuild.
    const int other = lines.createLine();
    lines.setSelectedLineId(other);
    const auto name = stations.forGroup(groups[1])->name;
    require(rail.addStationToSelectedLine(stations.forGroup(groups[1])->id) &&
            rail.addStationToSelectedLine(stations.forGroup(groups[0])->id), "second route");
    state.clear();
    require(edit.enter(state, scenery, groups[1]), "cannot edit station");
    edit.inspect(state, scenery, parts[1]);
    edit.deleteSelection(state, scenery);
    line = lines.line(route);
    require(!state.inGroup() && !scenery.find(groups[1]) && !stations.forGroup(groups[1]) &&
            !train->active && !line->isUsable && line->controlPoints.size() == 3 &&
            line->controlPoints[1].isInvalidStation() && line->controlPoints[1].removedStationName == name &&
            line->invalidReason.find(name) != std::string::npos &&
            lines.line(other)->controlPoints[0].isInvalidStation(), "missing station did not interrupt all routes");
    edit.choose(state, "sidePlatform");
    const int rebuilt = scenery.find(edit.stamp(state, scenery, {{20,0,0}}))->parent;
    scenery.rename(rebuilt, name);
    rail.syncStations();
    require(!line->isUsable && line->controlPoints[1].isInvalidStation(), "same name stole a missing stop");
    rapidjson::Document saved, objects;
    rail.serialize(saved, saved.GetAllocator());
    scenery.serialize(objects, objects.GetAllocator());
    ScenerySystem scene2;
    RailSystem rail2;
    require(scene2.loadCatalog(data) && scene2.unserialize(objects) && rail2.unserialize(saved), "missing stop save");
    rail2.bindScenery(&scene2);
    rail2.syncStations();
    auto* restored = rail2.lineManager().line(route);
    const int replacement = rail2.stationManager().forGroup(rebuilt)->id;
    require(restored && !restored->isUsable && restored->controlPoints[1].removedStationName == name &&
            !rail2.replaceMissingStation(route,0,replacement) && rail2.replaceMissingStation(route,1,replacement) &&
            restored->isUsable && restored->controlPoints[1].stationId == replacement &&
            !rail2.lineManager().line(other)->isUsable, "missing stop replacement changed the wrong route");
}

void testStationLayout(const rapidjson::Document& catalog)
{
    ScenerySystem scenery;
    RailSystem rail;
    require(scenery.loadCatalog(catalog),"station catalog");
    rail.bindScenery(&scenery);
    auto& net = rail.network();
    auto& stations = rail.stationManager();
    SceneryEditingController edit;
    EditorState state;
    edit.choose(state,"sideTrack");
    int deck = edit.stamp(state,scenery,{{0,0,0}});
    int group = scenery.find(deck)->parent;
    require(group && scenery.find(group)->station && scenery.find(group)->name.find("Station ") == 0,"station creation");
    require(net.segments().size()==1 && stations.forGroup(group)->platforms.size()==1,"combined prefab");
    const int trackId = stations.forGroup(group)->platforms.front();
    const int occupied = stations.platform(trackId)->spans[0].segmentId;
    int end = net.segment(occupied)->endNode;
    const int outer = net.createNode({12,0,1.6f});
    const int extension = net.createSegment(end,outer);
    const int branch = net.createSegment(end,net.createNode({6,0,7}));
    rail.syncStations();
    auto length = [&]{return stations.platform(trackId)->length();};
    require(std::abs(length()-2.4f)<.02f && stations.platform(trackId)->spans.size()==1 &&
        stations.forGroup(group)->platforms.size()==1,"connection propagated ownership");
    const int extra = edit.stamp(state,scenery,{{2.4f,0,0}},deck);
    require(extra && scenery.find(extra)->parent == group && net.segments().size()==3 &&
        std::abs(length()-4.8f)<.02f,"extension did not reuse part of existing track");
    require(!scenery.canMove(group) && !scenery.setPose(group,{{1,0,0}}),"moved externally connected station");
    require(scenery.transformConflict(group, {{0,0,30}}, false) == SceneryConflict::Connected &&
            scenery.transformConflict(group, {{6,0,0}}, true) == SceneryConflict::Track &&
            scenery.transformConflict(group, {{0,0,30}}, true) == SceneryConflict::None &&
            net.segments().size() == 3, "station preview missed a conflict or modified the network");
    const int copy = scenery.duplicate(group,{0,0,30});
    require(copy && scenery.find(copy)->name!=scenery.find(group)->name && net.segments().size()==5,
            "station copy included external connections");
    const int copyId = stations.forGroup(copy)->platforms.front();
    require(std::abs(stations.platform(copyId)->length()-4.8f)<.03f,"copy included uncovered track");
    require(scenery.canMove(copy) && scenery.setPose(copy,{{5,0,32},90}),"isolated station should move");
    rail.syncStations();
    require(std::abs(stations.platform(copyId)->length()-4.8f)<.03f,"station rotation lost rails");
    require(scenery.remove(extra),"remove platform");
    rail.syncStations();
    require(std::abs(length()-2.4f)<.02f && net.segment(extension) && net.segment(branch),"shrinking deleted rails");
    require(rail.deleteTrack(occupied) && stations.platform(trackId)->spans.empty(),"disconnected track must survive");
    const int restored = net.createSegmentWithTangents(net.createNode({-1.2f,0,1.6f}),end,{2.4f,0,0},{2.4f,0,0});
    rail.syncStations();
    require(stations.platform(trackId)->spans.front().segmentId==restored,"reconnect changed track identity");
    RailSplitResult split;
    require(net.splitSegment(restored,1.2f,split),"split station");
    rail.syncStations();
    require(stations.platform(trackId)->spans.size()==2 && std::abs(length()-2.4f)<.02f,"split lost membership");
    edit.choose(state,"sidePlatform");
    int opposite = edit.stamp(state,scenery,{{0,0,3.2f},180});
    require(scenery.find(opposite)->parent == group && stations.forGroup(group)->platforms.size()==1,
            "opposite face duplicated station track");
    edit.choose(state,"sideTrack");
    int other = edit.stamp(state,scenery,{{0,0,-3.2f}});
    require(scenery.find(other)->parent==group && stations.forGroup(group)->platforms.size()==2,"parallel platform");
    const int stationId = stations.forGroup(group)->id;
    const int second = stations.forGroup(group)->platforms.back();
    const int distant = stations.createStation(rail.anchorManager().createAnchor({extension,6}),"Legacy");
    int lineId=rail.lineManager().createLine();
    rail.lineManager().setSelectedLineId(lineId);
    require(rail.addStationToSelectedLine(stationId) && rail.addStationToSelectedLine(distant),"add stations");
    auto* line=rail.lineManager().line(lineId);
    require(line->isUsable && line->controlPoints.front().resolvedPlatform == trackId,"auto choose reachable track");
    require(rail.choosePlatform(lineId,0,second) && !line->isUsable,"forced disconnected track silently rerouted");
    require(rail.choosePlatform(lineId,0,trackId) && line->isUsable,"explicit choice failed");
    rapidjson::Document data, objects;
    rail.serialize(data,data.GetAllocator());
    scenery.serialize(objects,objects.GetAllocator());
    ScenerySystem scene2;
    RailSystem rail2;
    require(scene2.loadCatalog(catalog) && scene2.unserialize(objects) && rail2.unserialize(data),"station save roundtrip");
    rail2.bindScenery(&scene2);
    rail2.syncStations();
    require(rail2.stationManager().forGroup(group)->id == stationId &&
        rail2.lineManager().line(lineId)->controlPoints[0].requestedPlatform==trackId &&
        rail2.lineManager().line(lineId)->isUsable,"lost saved platform preference");
    require(scene2.remove(group),"station removal");
    rail2.syncStations();
    const auto* broken = rail2.lineManager().line(lineId);
    require(!rail2.stationManager().forGroup(group) && rail2.network().segment(extension) &&
            !broken->isUsable && broken->controlPoints[0].isInvalidStation() &&
            broken->controlPoints[0].requestedPlatform == InvalidRailPlatformId,
            "ordinary demolition removed railway or left a stale stop");
    require(rail2.lineManager().removeControlPointAt(lineId, 0, rail2.network(), rail2.anchorManager(),
            rail2.stationManager(), rail2.routePointManager()) && broken->controlPoints.size() == 1 &&
            broken->controlPoints[0].stationId == distant, "removing a missing stop changed the other stop");
}

void testScenery()
{
    using Edit = SceneryEditingController;
    ScenerySystem system;
    const auto path = std::filesystem::path(__FILE__).parent_path().parent_path() / "Asset/Blocks/Scenery.json";
    std::ifstream stream(path);
    std::string json((std::istreambuf_iterator<char>(stream)), {});
    rapidjson::Document data;
    data.Parse(json.c_str());
    require(system.loadCatalog(data), "scenery catalog failed");
    testOwnership(data);
    testGridGrouping(data);
    testPlacementConflicts(data);
    testStationLayout(data);
    testPlannedRailway(data);
    testStationSnap(data);
    testStationKits(data);
    testDenseScenery(data);
    require(system.findDefinition("cube")->category == SceneryCategory::Basic &&
            system.findDefinition("deck")->category == SceneryCategory::Station &&
            system.findDefinition("floor")->category == SceneryCategory::Structure &&
            system.findDefinition("foundation")->category == SceneryCategory::Foundation &&
            system.findDefinition("bench")->category == SceneryCategory::Decoration &&
            system.findDefinition("stationShell")->category == SceneryCategory::Prefab, "wrong catalogue tab");
    for (const auto& def : system.catalog())
        require(def.isTemplate() == (def.category == SceneryCategory::Prefab),
                "wrong prefab scope");
    const SceneryPose root{{11, 3, -2}, 37};
    const int shell = system.place("stationShell", 0, root);
    require(shell && system.find(shell)->isGroup() && system.childCount(shell) == 9 &&
            !system.place("stationShell", shell, root), "shell must instantiate one non-nested group");
    Edit preview;
    EditorState state;
    preview.selected = shell;
    state.setMode(EditorMode::DuplicateObject);
    preview.cancel();
    state.clear();
    require(system.nodes().size() == 10 && system.worldPose(shell).position.distance(root.position) < .001f,
            "cancelled copy changed the world");
    state.setMode(EditorMode::DuplicateObject);
    const vec3 drop(-6,2,0);
    require(preview.transformSelection(state, system, drop) && preview.selected != shell &&
            system.worldPose(preview.selected).position.distance(drop) < .001f &&
            system.childCount(preview.selected) == 9 && system.remove(preview.selected),
            "copy placement did not use the confirmed cursor position");
    const auto originalCount = system.nodes().size();
    const int another = system.place("stationShell", 0, {{2,0,2}, 90});
    require(another != shell && system.childCount(another) == 9 && system.remove(another) &&
            system.nodes().size() == originalCount && system.remove(shell), "shell instances shared ownership");
    state.clear();
    const int second = system.place("half", 0, root);
    const int group = system.createGroup(second);
    require(!system.createGroup(0) && !system.createGroup(group), "empty or nested group accepted");
    Edit editor;
    require(editor.enter(state, system, group), "cannot enter group");
    const SceneryPose point = Edit::gridPose(root, root.transform({.51f,.25f,-1.1f}), .5f, 90);
    const int part = system.place("cube", state.groupId(), point, 2, 3);
    require(part && system.find(part)->local.position.distance({.5f,.25f,-1}) < .0001f,
            "rotated local grid or automatic parenting failed");
    require(std::abs(system.worldPose(part).yaw - 127) < .001f, "local rotation lost");
    const int loose = system.place("cube", 0, {point.position + vec3(0,1,0)});
    const int foreign = system.place("cube", 0, {point.position + vec3(0,2,0)});
    require(!system.createGroup(part), "group member became nested group");
    const int other = system.createGroup(foreign);
    require(!editor.enter(state, system, other), "nested editing accepted");
    testBuilderDispatch(system, group, part, loose, foreign);
    EditorController sampler;
    sampler.browse(BuilderPage::Tools);
    require(sampler.state().setMode(EditorMode::SampleObject) && !sampler.sampleScenery(system, 0) &&
            sampler.state().isSampling() && sampler.sampleScenery(system, part) &&
            sampler.page() == BuilderPage::Build && sampler.state().mode() == EditorMode::PlaceObject &&
            !sampler.state().inGroup() && std::abs(sampler.scenery().yaw - 127.f) < .001f,
            "world sampling should open the catalogue without inheriting group membership");
    require(system.resolveTarget(part, 0) == group && system.resolveTarget(part, group) == part &&
            system.resolveTarget(loose, 0) == loose && !system.resolveTarget(loose, group) &&
            !system.resolveTarget(foreign, group), "wrong bulldozer scope");
    const Ray sight(point.position + vec3(0,5,0), {0,-1,0});
    float limit = 12;
    const int hit = system.pick(sight, limit);
    require(hit == foreign && !system.remove(system.resolveTarget(hit, group)) && system.find(part) &&
            system.find(foreign), "foreign object must occlude, never receive group demolition");
    require(system.remove(system.resolveTarget(hit, 0)) && !system.find(other) && !system.find(foreign),
            "world demolition did not remove entire group");
    limit = 12;
    require(system.pick(sight, limit) == loose && !system.remove(system.resolveTarget(loose, group)),
            "group demolition went through a loose part");
    require(system.remove(system.resolveTarget(loose, 0)) && system.find(part), "world loose demolition failed");
    const auto before = system.worldPose(part);
    require(system.setPivot(group, {4, 6, -1}) && system.worldPose(part).position.distance(before.position) < .001f,
            "moving a pivot moved children");
    require(system.rename(group, u8"山谷小站") && !system.rename(group, "") && system.setPose(group, {{5,2,1}, -45}), "group edit failed");
    const int copy = system.duplicate(group, {2,0,0});
    require(copy != group && system.childCount(copy) == 2, "copy contents missing");
    require(system.remove(system.resolveTarget(part, group)) && system.find(second) && system.find(group) &&
            system.childCount(copy) == 2, "member deletion affected group or independent copy");
    editor.leave(state, system);
    require(!state.groupId() && editor.selected == group, "failed to exit group");
    rapidjson::Document save, savedAgain;
    system.serialize(save, save.GetAllocator());
    ScenerySystem restored;
    require(restored.loadCatalog(data) && restored.unserialize(save), "group load failed");
    restored.serialize(savedAgain, savedAgain.GetAllocator());
    require(save == savedAgain && restored.find(group)->name == u8"山谷小站", "scenery changed on save/load");
    for (auto& item : save.GetArray())
        if (item["Id"].GetInt() == group)
            item["Parent"].SetInt(copy);
    require(!restored.unserialize(save) && restored.childCount(copy) == 2, "invalid nesting replaced world data");
    const auto single = restored.worldPose(second);
    require(restored.ungroup(group) && !restored.find(second)->parent &&
            restored.worldPose(second).position.distance(single.position) < .001f, "ungroup changed world pose");
    require(restored.createGroup(second) && restored.worldPose(second).position.distance(single.position) < .001f,
            "regroup changed world pose");
    const auto* longFence = system.findDefinition("picket");
    const auto* shortFence = system.findDefinition("short");
    const auto* deck = system.findDefinition("deck");
    require(longFence && shortFence && deck && longFence->sockets.size() == 2 && shortFence->sockets.size() == 2 &&
            deck->sockets.size() == 2, "missing sample sockets");
    const auto& end = longFence->sockets[1];
    const auto& start = shortFence->sockets[0];
    require(end.type == start.type && end.type != deck->sockets[0].type, "socket types not distinct");
    const auto target = root.compose(end.pose);
    const auto joined = Edit::joinSockets(target, start.pose);
    require(joined.transform(start.pose.position).distance(target.position) < .0001f &&
            std::abs(std::remainder(joined.yaw + start.pose.yaw - target.yaw - 180.f, 360.f)) < .001f,
            "socket axes or endpoints disagree");
    const int fence = system.place("short", copy, joined);
    require(system.find(fence)->parent == copy && system.worldPose(fence).position.distance(joined.position) < .001f,
            "socket attachment replaced the build context");
    const auto square = Edit::footprint(root, root, {root.transform({15.5f,4,15.5f}),0}, .5f, Edit::Brush::Rectangle);
    require(square.size() == 1024 && square.back().yaw == root.yaw &&
            std::abs(square.back().position.y - root.position.y) < .001f &&
            Edit::footprint(root, root, {root.transform({16,4,15.5f}),0}, .5f, Edit::Brush::Rectangle).empty(),
            "batch limit or start plane changed");
    const SceneryPose last{root.transform({-1,0,1.5f}),root.yaw};
    require(Edit::footprint(root, root, last, .5f, Edit::Brush::Row).size() == 4 &&
            Edit::footprint(root, root, last, .5f, Edit::Brush::Rectangle).size() == 12, "incorrect rotated stamp");
}

void testCameraGestures()
{
    Scene scene;
    SceneMgr::shared()->setCurrentScene(&scene);
    std::unique_ptr<Camera> perspective(Camera::CreatePerspective(60, 1024, 768, 0.01f, 350));
    perspective->setOffsetPixel(0, 0);
    std::unique_ptr<EditorCamera> camera(EditorCamera::create(perspective.get()));
    scene.setDefaultCamera(camera.get());
    Quaternion orientation;
    orientation.fromEulerAngle(vec3(-50, 0, 0));
    camera->setRotateQ(orientation);
    const vec3 pivot(20, 4, 10);
    camera->setCityBuilderView(pivot, 42.0f);

    const Camera& view = *camera;
    require(perspective->fogReferenceDistance() == 0.f && view.fogReferenceDistance() == 42.f,
            "only the builder should offset fog to its focus");
    testHandles(*camera, pivot);
    CameraBookmarks views;
    views.record(1, *camera);
    const vec2 start(200, 220);
    const vec3 initial = camera->getPos();
    camera->onMousePress(TZW_MOUSE_BUTTON_RIGHT, start);
    require(!camera->onMouseRelease(TZW_MOUSE_BUTTON_RIGHT, start + vec2(1, 1)), "single right click must reach the tool");
    require(camera->getPos().distance(initial) < 0.001f, "click moved the camera");

    const vec3 direction = camera->getTransform().forward();
    camera->onMousePress(TZW_MOUSE_BUTTON_MIDDLE, start);
    camera->onMouseMove(start + vec2(25, 0));
    require(camera->getPos().x < initial.x && camera->getTransform().forward().distance(direction) < .001f,
            "middle drag must pan without rotating");
    require(camera->onMouseRelease(TZW_MOUSE_BUTTON_MIDDLE, start), "middle drag must be consumed");

    camera->onMousePress(TZW_MOUSE_BUTTON_RIGHT, start);
    camera->onMouseMove(start + vec2(25, 0));
    require(camera->getTransform().forward().distance(direction) > .01f, "right drag did not rotate");
    require(camera->onMouseRelease(TZW_MOUSE_BUTTON_RIGHT, start), "returning to the starting pixel cancelled a tool");
    camera->onMousePress(TZW_MOUSE_BUTTON_RIGHT, start);
    require(camera->onMouseRelease(TZW_MOUSE_BUTTON_RIGHT, start + vec2(40, 20)), "right drag must be consumed");
    require(camera->getPos().y > initial.y, "moving the mouse up must steepen the view");
    const auto focus = [&]() { return camera->getPos() + camera->getTransform().forward() * camera->focusDistance(); };
    require(pivot.distance(focus()) < 0.001f, "orbit moved the point being observed");
    require(camera->onScroll(vec2(0, -1)) && camera->focusDistance() > 42, "scroll down must zoom out");
    require(pivot.distance(focus()) < 0.001f, "centered zoom out moved the focus");
    require(view.fogReferenceDistance() == camera->focusDistance(), "zoom left fog behind the focus");

    camera->onKeyPress(TZW_KEY_W);
    camera->logicUpdate(0.05f);
    require(focus().distance(pivot) > 0.1f, "W did not pan");
    EditorCamera::setInputBlocked(true);
    camera->logicUpdate(0.05f);
    EditorCamera::setInputBlocked(false);
    const vec3 stopped = focus();
    camera->logicUpdate(0.05f);
    require(stopped.distance(focus()) < 0.001f, "capturing input left a movement key stuck");
    rapidjson::Document saved;
    views.serialize(saved, saved.GetAllocator());
    CameraBookmarks loaded;
    loaded.unserialize(saved);
    require(!loaded.recall(0, *camera) && loaded.recall(1, *camera) && camera->getPos().distance(initial) < .001f &&
            camera->focusPosition().distance(pivot) < .001f, "camera bookmark changed after a round trip");
    require(view.fogReferenceDistance() == 42.f, "bookmark did not restore the fog reference");
    camera->setMode(EditorCamera::Mode::Free);
    require(view.fogReferenceDistance() == 0.f && view.getNear() == perspective->getNear() &&
            view.getFar() == perspective->getFar(), "free/cab camera inherited the builder view range");
    camera->setMode(EditorCamera::Mode::CityBuilder);
    require(view.fogReferenceDistance() == 42.f, "returning to builder lost the fog reference");
    camera->setCityBuilderView(pivot, 1000.f);
    camera->setCityBuilderView(pivot, 1000.f);
    require(view.fogReferenceDistance() == 280.f && view.getFar() == 630.f && view.getNear() > .01f,
            "zoom extended its own limit or clipped the far side of the layout");
}

void testVegetationBrush(const TerrainEditSystem& terrain, const vec3& center)
{
    auto paint = [&](float radius, float density, bool drag) {
        LayoutVegetation plants;
        VegetationEditingController brush;
        brush.radius = radius;
        brush.grassDensity = density;
        brush.beginStroke(PlantKind::Grass, center, terrain, plants);
        brush.extendStroke(center, terrain, plants);
        rapidjson::Document stamped;
        plants.serialize(stamped, stamped.GetAllocator());
        if (drag)
        {
            const vec3 end = center + vec3(1.5f, 0, 0);
            brush.extendStroke(end, terrain, plants);
            rapidjson::Document swept;
            plants.serialize(swept, swept.GetAllocator());
            require(swept["SimpleGrass"].Size() > stamped["SimpleGrass"].Size(), "drag failed to plant fresh ground");
            brush.extendStroke(center, terrain, plants);
            plants.serialize(stamped, stamped.GetAllocator());
            require(swept == stamped, "retracing one stroke stacked plants");
            brush.endStroke();
            brush.extendStroke(end + vec3(2, 0, 0), terrain, plants);
            plants.serialize(stamped, stamped.GetAllocator());
            require(swept == stamped, "brush continued planting after release");
        }
        for (const auto& pos : stamped["SimpleGrass"].GetArray())
        {
            const float x = pos[0].GetFloat() - center.x;
            const float z = pos[2].GetFloat() - center.z;
            const float dx = x - std::clamp(x, 0.f, drag ? 1.5f : 0.f);
            require(dx * dx + z * z <= radius * radius + 0.001f, "plant escaped the brush footprint");
            require(std::abs(pos[1].GetFloat() - center.y) < 0.02f, "plant did not meet the edited surface");
        }
        return stamped["SimpleGrass"].Size();
    };
    const auto dense = paint(1.4f, 2.f, false);
    require(dense > paint(1.4f, 0.3f, false), "density failed to change a stamp");
    require(paint(2.4f, 2.f, false) > dense, "radius failed to change the affected area");
    paint(1.4f, 2.f, true);
}

void testLandscape(TerrainEditSystem& terrain, const vec3& center)
{
    const auto file = std::filesystem::path(__FILE__).parent_path().parent_path() / "Asset/Blocks/Scenery.json";
    std::ifstream stream(file);
    std::string json((std::istreambuf_iterator<char>(stream)), {});
    rapidjson::Document data;
    data.Parse(json.c_str());
    ScenerySystem system;
    require(system.loadCatalog(data), "landscape catalog failed");
    const int shell = system.place("stationShell", 0, {center,45});
    const vec3 uphill = center + vec3(1,0,0);
    const int bench = system.place("bench", shell, {uphill,90});
    const int lamp = system.place("lamp", 0, {uphill,0});
    RailNetwork network;
    const auto a = network.createNode(uphill);
    const auto b = network.createNode(uphill + vec3(5,0,0));
    const auto rail = network.createSegment(a, b);

    LayoutVegetation forest;
    forest.plant(PlantKind::Tree, uphill);
    forest.plant(PlantKind::Grass, center - vec3(1,0,0));
    const auto before = forest.revision();
    TerrainSurfaceBrush slope;
    slope.tool = TerrainSurfaceTool::Slope;
    slope.centerWorld = center;
    slope.radius = 2;
    slope.strength = 1;
    slope.gradient = {.5f,0};
    slope.hardness = 1;
    slope.targetHeight = center.y;
    require(terrain.applySurfaceBrush(slope).changed, "slope stamp made no changes");
    float surface = 0;
    require(terrain.surfaceHeightNear(uphill, 2, surface) && std::abs(surface - center.y - .5f) < .02f,
            "slope did not respect the chosen grade and edge hardness");
    require(forest.revision() == before, "unlinked vegetation moved");
    forest.followSurface(terrain,center,2,4);
    rapidjson::Document roots;
    forest.serialize(roots, roots.GetAllocator());
    require(std::abs(roots["SimpleTree"][0][1].GetFloat() - surface) < .01f &&
            std::abs(roots["SimpleGrass"][0][1].GetFloat() - center.y + .5f) < .02f,
            "linked vegetation did not follow the slope");
    require(network.segment(rail) && network.node(a)->position.distance(uphill) < .001f &&
            system.worldPose(lamp).position.distance(uphill) < .001f &&
            system.worldPose(bench).position.distance(uphill) < .001f &&
            system.worldPose(shell).position.distance(center) < .001f, "terrain moved a fixed object");
    const int copy = system.duplicate(shell,{4,0,0});
    require(system.childCount(copy) == 10 && forest.revision() == before + 2, "station copied the forest");
    forest.eraseStroke(center,center,2);
    require(system.childCount(shell) == 10 && system.childCount(copy) == 10 && network.segment(rail) &&
            forest.canPlant(uphill,1), "eraser affected the station, rail or spacing index");

    LayoutWater water;
    require(water.place({center,2}) && water.place({center + vec3(0,.5f,0),1}), "water placement failed");
    rapidjson::Document saved;
    water.serialize(saved, saved.GetAllocator());
    LayoutWater restored;
    require(restored.unserialize(saved) && restored.find(1)->radius == 1, "water snapshot lost extent");
    const Ray down(center + vec3(0,3,0),{0,-1,0});
    require(restored.pick(down,10) == 1 && restored.remove(1) && restored.pick(down,10) == 0 &&
            restored.pick(down,2) == -1 && system.find(shell), "water removal crossed layers or scope");
}

void testPlantingModes(const TerrainEditSystem& terrain, vec3 center)
{
    using Mode = VegetationEditingController::Mode;
    EditorController editor;
    auto& brush = editor.vegetation();
    LayoutVegetation plants;
    const vec3 start = center - vec3(2,0,0);
    editor.state().setMode(EditorMode::PlaceVegetation);
    brush.mode = Mode::Path;
    brush.pathStep = 1;
    brush.spacing = .75f;
    brush.beginStroke(PlantKind::Tree, start, terrain, plants);
    brush.extendStroke(start + vec3(.6f,0,0), terrain, plants);
    brush.extendStroke(center, terrain, plants);
    brush.extendStroke(center + vec3(0,0,1.7f), terrain, plants);
    require(editor.cancelPreview(true) && editor.state().canInspect(), "path tool didn't cancel");
    brush.extendStroke(center + vec3(0,0,2.5f), terrain, plants);
    rapidjson::Document saved;
    plants.serialize(saved, saved.GetAllocator());
    require(saved["SimpleTree"].Size() == 4 &&
            std::abs(saved["SimpleTree"][3][2].GetFloat() - center.z - 1) < .001f,
            "path spacing reset at a bend or continued after release");
    require(!plants.canPlant(start + vec3(.3f,0,0), .75f), "existing tree did not block planting");
    LayoutVegetation loaded;
    require(loaded.unserialize(saved) && !loaded.canPlant(start,.5f), "spacing index missing after load");
    editor.state().setMode(EditorMode::PlaceVegetation);
    brush.mode = Mode::Erase;
    brush.radius = .3f;
    brush.beginStroke(PlantKind::Tree, start, terrain, loaded);
    brush.extendStroke(center, terrain, loaded);
    require(editor.cancelPreview(true), "eraser didn't cancel");
    brush.extendStroke(center + vec3(0,0,2), terrain, loaded);
    loaded.serialize(saved,saved.GetAllocator());
    require(saved["SimpleTree"].Size() == 1 && loaded.canPlant(start,.5f),
            "swept eraser skipped plants or kept erasing after cancellation");

    LayoutVegetation mixed;
    brush.mode = Mode::Density;
    brush.radius = 2.6f;
    brush.treeDensity = 2;
    brush.mixed = true;
    brush.spacing = .55f;
    brush.beginStroke(PlantKind::Tree,center,terrain,mixed);
    brush.endStroke();
    mixed.serialize(saved,saved.GetAllocator());
    require(!saved["SimpleTree"].Empty() && !saved["SimpleGrass"].Empty(), "mixed stroke had only one species");
    std::vector<vec2> positions;
    for (const char* key : {"SimpleTree","SimpleGrass"})
        for (const auto& root : saved[key].GetArray())
        {
            const vec2 pos(root[0].GetFloat(), root[2].GetFloat());
            for (const auto& p : positions)
                require((pos-p).length() >= .549f, "tree/grass spacing was violated");
            positions.push_back(pos);
        }
}

void testAvatarVisit()
{
    GameMap map;
    // An empty terrain snapshot initializes CPU voxel storage without a renderer.
    const auto file = std::filesystem::temp_directory_path() / ("CubeAvatar-"
        + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    std::ofstream(file) << R"({"Version":2,"WidthVoxels":)" << map.widthVoxels()
        << R"(,"HeightVoxels":)" << map.heightVoxels() << R"(,"DepthVoxels":)" << map.depthVoxels()
        << R"(,"BlockSize":1,"PageSize":64,"PageCount":0,"PageOrder":"LinearPageIdAscending"})";
    std::filesystem::path pages = file;
    pages += ".bin";
    const bool loaded = map.unserializeTerrainSnapshot(file, pages);
    std::filesystem::remove(file);
    require(loaded, "avatar terrain fixture failed");
    for (int x = 30; x <= 36; ++x)
        for (int z = 30; z <= 36; ++z)
            for (int y = 9; y <= 22; ++y)
                map.writeVoxelDensity(x, y, z, y < 12 ? 0 : 255);
    TerrainEditSystem terrain;
    terrain.bind(&map, nullptr, nullptr);
    const vec3 center = map.getMapOffset() + vec3(33, 11.5f, 33);
    testVegetationBrush(terrain, center);
    testPlantingModes(terrain, center);

    std::unique_ptr<Camera> builder(Camera::CreatePerspective(60, 1024, 768, 0.01f, 350));
    const vec3 overview = map.getMapOffset() + vec3(33, 20, 35);
    builder->setPos(overview);
    builder->setRotateE(-80, 0, 0);
    AvatarCamera avatar(*builder);
    require(!avatar.onKeyPress(TZW_KEY_W), "an inactive avatar consumed Builder input");
    require(avatar.beginVisit(*builder, terrain), "avatar could not enter the edited landscape");
    const vec3 entry = avatar.getPos();
    require(std::abs(entry.y - (map.getMapOffset().y + 11.5f + 1.65f)) < 0.02f, "incorrect eye height");
    require(avatar.getTransform().forward().y > -0.01f, "avatar kept the aerial pitch");
    require(!avatar.onKeyPress(TZW_KEY_TAB) && !avatar.onKeyRelease(TZW_KEY_TAB), "Tab changed the visit");

    avatar.onKeyPress(TZW_KEY_W);
    avatar.logicUpdate(0.1f);
    const vec3 walked = avatar.getPos();
    require(walked.z < entry.z && std::abs(walked.y - entry.y) < 0.01f, "avatar did not walk on the surface");
    avatar.onMouseMove(vec2(500, 200));
    avatar.onMouseMove(vec2(505, 205));
    require(avatar.getTransform().forward().y > 0, "avatar could not look around");
    auto state = GameState::shared();
    require(state->getPlayerMode() == PlayerMode::Builder, "world should start in Builder");
    state->enterAvatar();
    state->enterAvatar();
    require(state->getPlayerMode() == PlayerMode::Avatar, "entering twice must not toggle back");
    require(avatar.onKeyRelease(TZW_KEY_ESCAPE) && state->getPlayerMode() == PlayerMode::Builder,
        "Escape must leave the visit");
    state->enterAvatar();
    require(!avatar.onMouseRelease(TZW_MOUSE_BUTTON_LEFT, vec2()), "world click ended the visit");
    require(avatar.onMouseRelease(TZW_MOUSE_BUTTON_RIGHT, vec2()) && state->getPlayerMode() == PlayerMode::Builder,
        "secondary click must leave the visit");
    avatar.endVisit();
    avatar.logicUpdate(0.1f);
    require(avatar.getPos().distance(walked) < 0.001f && builder->getPos().distance(overview) < 0.001f,
        "visit moved the workbench camera or left walking active");

    builder->setRotateE(80, 0, 0);
    require(!avatar.beginVisit(*builder, terrain), "sky is not a valid entry point");
    testLandscape(terrain, center);
}

void testPlantedVegetation()
{
    LayoutVegetation vegetation;
    vegetation.plant(PlantKind::Tree, vec3(1, 2, 3));
    vegetation.plant(PlantKind::Grass, vec3(4, -5, 6));
    vegetation.plant(PlantKind::Tree, vec3(7, 8, 9));
    require(vegetation.remove({PlantKind::Tree, 0}), "tree removal failed");
    require(!vegetation.remove({PlantKind::Grass, 1}), "removed a nonexistent grass clump");

    rapidjson::Document snapshot;
    vegetation.serialize(snapshot, snapshot.GetAllocator());
    LayoutVegetation restored;
    require(restored.unserialize(snapshot), "vegetation load failed");
    require(restored.unserialize(snapshot), "reloading the same vegetation failed");
    rapidjson::Document invalid;
    invalid.Parse(R"({"SimpleTree":[],"SimpleGrass":[[1,2]]})");
    require(!restored.unserialize(invalid), "accepted an incomplete plant position");
    rapidjson::Document saved;
    restored.serialize(saved, saved.GetAllocator());
    require(snapshot == saved && saved["SimpleTree"].Size() == 1 && saved["SimpleGrass"].Size() == 1
        && saved["SimpleTree"][0][0].GetFloat() == 7 && saved["SimpleGrass"][0][1].GetFloat() == -5,
        "save/load changed the remaining plant kinds or positions");
}

void testBulldozerRailTargets()
{
    RailSystem rail;
    auto& network = rail.network();
    const auto makeTrack = [&](float height) {
        const auto a = network.createNode(vec3(0, height, 0));
        const auto b = network.createNode(vec3(10, height, 0));
        return network.createSegment(a, b);
    };
    const auto low = makeTrack(1);
    const auto high = makeTrack(6);
    const Ray sightline(vec3(5, 14, 0), vec3(0, -1, 0));
    float limit = 20;
    require(rail.pickTrack(sightline, limit) == high && limit < 8, "stacked tracks must pick the nearest visible segment");
    limit = 4;
    require(rail.pickTrack(sightline, limit) == InvalidRailSegmentId, "a nearer hillside must hide the rail");

    const auto platform = rail.anchorManager().createAnchor({high, 2});
    const auto station = rail.stationManager().createStation(platform);
    const auto marker = rail.anchorManager().createAnchor({high, 7});
    const auto point = rail.routePointManager().createRoutePoint(marker);
    require(rail.deleteObject(RailInspectTarget::station(station)), "station demolition failed");
    require(!rail.stationManager().station(station) && rail.routePointManager().routePoint(point) && network.segment(high),
        "removing a station should preserve its track and other points");
    const auto highTarget = RailInspectTarget::track(high);
    require(highTarget.isValid() && highTarget.equals(RailInspectTarget::track(high)) &&
            !highTarget.equals(RailInspectTarget::track(low)), "track inspection lost the segment identity");
    require(rail.deleteObject(highTarget), "track demolition failed");
    require(!rail.routePointManager().routePoint(point) && !rail.anchorManager().anchor(marker), "track left an orphaned point");
    limit = 20;
    require(rail.pickTrack(sightline, limit) == low, "lower track should be exposed after removal");
}
}

int main()
{
    try
    {
        testBuilderFeedback();
        testRailLabelLayout();
        testManualSaves();
        testAutoSlots();
        testScenery();
        testSceneryUnload();
        testCameraGestures();
        testAvatarVisit();
        testBulldozerRailTargets();
        testPlantedVegetation();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
