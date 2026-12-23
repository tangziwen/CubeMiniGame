#ifndef TZW_BUILDER_PICKING_H
#define TZW_BUILDER_PICKING_H

#include "Math/vec3.h"
#include "CubeGame/LayoutVegetation.h"
#include "CubeGame/Rail/RailInspectTarget.h"

namespace tzw {

class TerrainEditSystem;
class GamePart;

namespace BuilderPicking
{
// Only the nearest domain has a target. Resolve group ownership after the visibility test.
struct WorldHit
{
    int scenery = 0;
    PlantTarget plant;
    GamePart* part = nullptr;
    RailInspectTarget railObject;
};
WorldHit pickWorld(vec2 cursor);
bool acceptsWorldPointer(vec2 cursor);
bool pickTerrain(const TerrainEditSystem& terrain, vec2 cursor, vec3& hit);
}
}

#endif // TZW_BUILDER_PICKING_H
