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
    enum class Mode { Single, Density, Path, Erase };
    Mode mode = Mode::Density;
    bool mixed = false;
    float treeFraction = .35f;
    float spacing = 0.f;
    float pathStep = 5.f;
    float radius = 5.0f;
    float treeDensity = 0.04f;
    float grassDensity = 0.8f;
    float& density(PlantKind kind);

    bool handlePrimaryClick(const EditorState& state, vec2 cursor);
    void dragTo(const EditorState& state, vec2 cursor);
    void endStroke();
    void updatePreview(const EditorState& state);
    bool previewVisible() const { return m_previewVisible; }

    void beginStroke(PlantKind kind, const vec3& ground, const TerrainEditSystem& terrain, LayoutVegetation& plants);
    void extendStroke(const vec3& ground, const TerrainEditSystem& terrain, LayoutVegetation& plants);

private:
    void plantSample(vec3 point, uint32_t seed, const TerrainEditSystem& terrain, LayoutVegetation& plants);
    float m_toNext = 0;
    uint32_t m_sample = 0;
    void paintSegment(const vec3& start, const vec3& end, const TerrainEditSystem& terrain, LayoutVegetation& plants);
    bool m_previewVisible = false;
    bool m_painting = false;
    bool m_releasePending = false;
    PlantKind m_kind = PlantKind::Tree;
    vec3 m_lastGround;
    float m_cellSize = 1.f;
    uint32_t m_seed = 0;
    std::unordered_set<uint64_t> m_paintedCells;
};

} // namespace tzw

#endif // TZW_VEGETATION_EDITING_CONTROLLER_H
