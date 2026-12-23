#include "2D/GUIWindowMgr.h"
#include "BuilderPicking.h"
#include "CubeGame/BuildingSystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/Rail/RailSystem.h"
#include "CubeGame/ScenerySystem.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "Engine/Engine.h"
#include "Scene/ScenePickingSystem.h"

namespace tzw {
namespace BuilderPicking {
namespace
{
bool overInterface(vec2 cursor)
{
    const vec2 size = Engine::shared()->winSize();
    return cursor.x < 0 || cursor.y < 0 || cursor.x >= size.x || cursor.y >= size.y
        || GUIWindowMgr::shared()->coversScreenPoint(cursor) || GUIWindowMgr::shared()->hasPointerCapture();
}

}

WorldHit pickWorld(vec2 cursor)
{
    Ray ray;
    float limit;
    if (!ScenePickingSystem::makeScreenRay(cursor, ray, &limit))
        return {};
    auto* world = GameWorld::shared();
    vec3 ground;
    auto* terrain = world->getTerrainEditSystem();
    if (terrain && terrain->raycast(ray.origin(), ray.direction(), limit, ground))
        limit = ground.distance(ray.origin()) + .05f;

    WorldHit hit;
    if (auto* rail = world->railSystem())
    {
        const auto track = rail->pickTrack(ray, limit);
        if (!rail->pickInspectTarget(ray, hit.railObject, limit) && track != InvalidRailSegmentId)
            hit.railObject = RailInspectTarget::track(track);
    }
    if (auto* plants = world->vegetation())
    {
        hit.plant = plants->pick(ray, limit);
        if (hit.plant.index >= 0)
            hit.railObject = {};
    }
    if (auto* scenery = world->scenery())
    {
        hit.scenery = scenery->pick(ray, limit);
        if (hit.scenery)
        {
            hit.plant = {};
            hit.railObject = {};
        }
    }
    if (auto* part = BuildingSystem::shared()->pickPart(ray, limit))
    {
        hit = {};
        hit.part = part;
    }
    return hit;
}

bool acceptsWorldPointer(vec2 cursor)
{
    return !Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_RIGHT)
        && !Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_MIDDLE) && !overInterface(cursor);
}

bool pickTerrain(const TerrainEditSystem& terrain, vec2 cursor, vec3& hit)
{
    Ray ray;
    float distance;
    return acceptsWorldPointer(cursor) && ScenePickingSystem::makeScreenRay(cursor, ray, &distance)
        && terrain.raycast(ray.origin(), ray.direction(), distance, hit);
}
}
}
