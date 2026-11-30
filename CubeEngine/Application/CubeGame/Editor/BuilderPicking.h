#ifndef TZW_BUILDER_PICKING_H
#define TZW_BUILDER_PICKING_H

#include "Math/vec3.h"

namespace tzw {

class TerrainEditSystem;

namespace BuilderPicking
{
bool acceptsWorldPointer(vec2 cursor);
bool pickTerrain(const TerrainEditSystem& terrain, vec2 cursor, vec3& hit);
}
}

#endif // TZW_BUILDER_PICKING_H
