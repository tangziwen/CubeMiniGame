#ifndef TZW_VEGETATION_EDITING_CONTROLLER_H
#define TZW_VEGETATION_EDITING_CONTROLLER_H

#include "CubeGame/Editor/EditorState.h"
#include <cstdint>
#include <unordered_set>

namespace tzw {

class TerrainEditSystem;

class VegetationEditingController
{
public:
    bool brushMode = true;
    float radius = 5.0f;
    float treeDensity = 0.04f;
    float grassDensity = 0.8f;
    float& density(PlantKind kind);

    bool handlePrimaryClick(const EditorState& state, vec2 cursor);
    void dragTo(const EditorState& state, vec2 cursor);
    void endStroke();
    void updatePreview(const EditorState& state);

    void beginStroke(PlantKind kind, const vec3& ground, const TerrainEditSystem& terrain, LayoutVegetation& plants);
    void extendStroke(const vec3& ground, const TerrainEditSystem& terrain, LayoutVegetation& plants);

private:
    void paintSegment(const vec3& start, const vec3& end, const TerrainEditSystem& terrain, LayoutVegetation& plants);
    bool m_painting = false;
    PlantKind m_kind = PlantKind::Tree;
    vec3 m_lastGround;
    float m_cellSize = 1.f;
    uint32_t m_seed = 0;
    std::unordered_set<uint64_t> m_paintedCells;
};

} // namespace tzw

#endif // TZW_VEGETATION_EDITING_CONTROLLER_H
