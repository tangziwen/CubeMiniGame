#include "2D/GUIWindowMgr.h"
#include "BuilderPicking.h"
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
