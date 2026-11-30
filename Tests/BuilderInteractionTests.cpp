#include "CubeGame/AvatarCamera.h"
#include "CubeGame/GameState.h"
#include "CubeGame/LayoutVegetation.h"
#include "CubeGame/Editor/VegetationEditingController.h"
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

    const vec2 start(200, 220);
    const vec3 initial = camera->getPos();
    camera->onMousePress(TZW_MOUSE_BUTTON_RIGHT, start);
    require(!camera->onMouseRelease(TZW_MOUSE_BUTTON_RIGHT, start + vec2(1, 1)), "single right click must reach the tool");
    require(camera->getPos().distance(initial) < 0.001f, "click moved the camera");

    camera->onMousePress(TZW_MOUSE_BUTTON_RIGHT, start);
    camera->onMouseMove(start + vec2(25, 0));
    require(camera->getPos().x < initial.x, "landscape must follow a right-button drag");
    require(camera->onMouseRelease(TZW_MOUSE_BUTTON_RIGHT, start), "returning to the starting pixel must still count as a drag");

    camera->onMousePress(TZW_MOUSE_BUTTON_MIDDLE, start);
    require(camera->onMouseRelease(TZW_MOUSE_BUTTON_MIDDLE, start + vec2(40, 20)), "middle drag must be consumed");
    require(camera->getPos().y > initial.y, "moving the mouse up must steepen the view");
    const auto focus = [&]() { return camera->getPos() + camera->getTransform().forward() * camera->focusDistance(); };
    require(pivot.distance(focus()) < 0.001f, "orbit moved the point being observed");
    require(camera->onScroll(vec2(0, -1)) && camera->focusDistance() > 42, "scroll down must zoom out");
    require(pivot.distance(focus()) < 0.001f, "centered zoom out moved the focus");

    camera->onKeyPress(TZW_KEY_W);
    camera->logicUpdate(0.05f);
    require(focus().distance(pivot) > 0.1f, "W did not pan");
    EditorCamera::setInputBlocked(true);
    camera->logicUpdate(0.05f);
    EditorCamera::setInputBlocked(false);
    const vec3 stopped = focus();
    camera->logicUpdate(0.05f);
    require(stopped.distance(focus()) < 0.001f, "capturing input left a movement key stuck");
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

void testAvatarVisit()
{
    GameMap map;
    // An empty terrain snapshot initializes CPU voxel storage without a renderer.
    const auto file = std::filesystem::temp_directory_path() / ("CubeAvatar-"
        + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    std::ofstream(file) << R"({"Version":2,"WidthVoxels":)" << map.widthVoxels()
        << R"(,"HeightVoxels":)" << map.heightVoxels() << R"(,"DepthVoxels":)" << map.depthVoxels()
        << R"(,"BlockSize":1,"PageSize":64,"PageCount":0,"PageOrder":"LinearPageIdAscending"})";
    const bool loaded = map.unserializeTerrainSnapshot(file.string(), file.string() + ".bin");
    std::filesystem::remove(file);
    require(loaded, "avatar terrain fixture failed");
    for (int x = 30; x <= 36; ++x)
        for (int z = 30; z <= 36; ++z)
            for (int y = 9; y <= 22; ++y)
                map.writeVoxelDensity(x, y, z, y < 12 ? 0 : 255);
    TerrainEditSystem terrain;
    terrain.bind(&map, nullptr, nullptr);
    testVegetationBrush(terrain, map.getMapOffset() + vec3(33, 11.5f, 33));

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
    require(rail.deleteTrack(high), "track demolition failed");
    require(!rail.routePointManager().routePoint(point) && !rail.anchorManager().anchor(marker), "track left an orphaned point");
    limit = 20;
    require(rail.pickTrack(sightline, limit) == low, "lower track should be exposed after removal");
}
}

int main()
{
    try
    {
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
