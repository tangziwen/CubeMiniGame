#include "VegetationEditingController.h"

#include "BuilderPicking.h"
#include "TerrainBrushPreview.h"
#include "2D/NotificationSystem.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "CubeGame/GameState.h"
#include "CubeGame/GameWorld.h"

#include <algorithm>
#include <cmath>

namespace tzw {
namespace
{
constexpr char PreviewName[] = "VegetationBrushPreview";

// One jittered sample per cell keeps density independent of frame rate and overlapping stamps.
uint32_t mixBits(uint32_t value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

float cellOffset(uint32_t seed)
{
    return static_cast<float>(mixBits(seed) >> 8) / 16777216.f;
}
}

float& VegetationEditingController::density(PlantKind kind)
{
    return kind == PlantKind::Tree ? treeDensity : grassDensity;
}

void VegetationEditingController::beginStroke(PlantKind kind, const vec3& ground,
    const TerrainEditSystem& terrain, LayoutVegetation& plants)
{
    m_paintedCells.clear();
    m_kind = kind;
    m_lastGround = ground;
    m_cellSize = 1.f / std::sqrt(density(kind));
    ++m_seed;
    m_painting = true;
    paintSegment(ground, ground, terrain, plants);
}

void VegetationEditingController::extendStroke(const vec3& ground, const TerrainEditSystem& terrain, LayoutVegetation& plants)
{
    if (!m_painting)
        return;
    const vec3 start = m_lastGround;
    const vec3 delta = ground - start;
    const float travel = std::hypot(delta.x, delta.z);
    if (travel < 0.001f)
        return;
    // Bound the cell search to a narrow strip even for a long diagonal drag.
    const int steps = std::max(1, static_cast<int>(std::ceil(travel / radius)));
    for (int i = 1; i <= steps; ++i)
    {
        const vec3 next = start + delta * (static_cast<float>(i) / steps);
        paintSegment(m_lastGround, next, terrain, plants);
        m_lastGround = next;
    }
}

void VegetationEditingController::paintSegment(const vec3& start, const vec3& end,
    const TerrainEditSystem& terrain, LayoutVegetation& plants)
{
    const vec3 delta = end - start;
    const float lengthSq = delta.x * delta.x + delta.z * delta.z;
    const auto cell = [this](float coordinate) { return static_cast<int>(std::floor(coordinate / m_cellSize)); };
    const int minX = cell(std::min(start.x, end.x) - radius);
    const int maxX = cell(std::max(start.x, end.x) + radius);
    const int minZ = cell(std::min(start.z, end.z) - radius);
    const int maxZ = cell(std::max(start.z, end.z) + radius);
    for (int z = minZ; z <= maxZ; ++z)
    {
        for (int x = minX; x <= maxX; ++x)
        {
            const uint64_t key = (uint64_t(uint32_t(x)) << 32) | uint32_t(z);
            if (m_paintedCells.count(key))
                continue;
            const uint32_t seed = mixBits(uint32_t(x)) ^ mixBits(uint32_t(z) + 0x9e3779b9u) ^ mixBits(m_seed);
            vec3 point((x + cellOffset(seed)) * m_cellSize, 0, (z + cellOffset(seed ^ 0x85ebca6bu)) * m_cellSize);
            const float t = lengthSq > 0 ? std::clamp(((point.x - start.x) * delta.x
                + (point.z - start.z) * delta.z) / lengthSq, 0.f, 1.f) : 0.f;
            const vec3 center = start + delta * t;
            const float dx = point.x - center.x, dz = point.z - center.z;
            if (dx * dx + dz * dz > radius * radius)
                continue;
            point.y = center.y;
            if (terrain.surfaceHeightNear(point, radius, point.y))
            {
                plants.plant(m_kind, point);
                m_paintedCells.insert(key);
            }
        }
    }
}

void VegetationEditingController::endStroke()
{
    m_painting = false;
    m_paintedCells.clear();
}

bool VegetationEditingController::handlePrimaryClick(const EditorState& state, vec2 cursor)
{
    if (state.module != EditorModuleId::Vegetation)
        return false;
    if (!BuilderPicking::acceptsWorldPointer(cursor))
        return true;
    auto* world = GameWorld::shared();
    auto* plants = world->vegetation();
    auto* terrain = world->getTerrainEditSystem();
    vec3 ground;
    if (!plants || !plants->isAvailable(state.plantKind) || !terrain || !BuilderPicking::pickTerrain(*terrain, cursor, ground))
    {
        NotificationSystem::shared()->push(u8"请指向可放置植被的地表", NotificationLevel::Warning);
        return true;
    }
    if (brushMode)
        beginStroke(state.plantKind, ground, *terrain, *plants);
    else
        plants->plant(state.plantKind, ground);
    return true;
}

void VegetationEditingController::dragTo(const EditorState& state, vec2 cursor)
{
    if (!m_painting)
        return;
    auto* world = GameWorld::shared();
    auto* terrain = world->getTerrainEditSystem();
    vec3 ground;
    if (state.module == EditorModuleId::Vegetation && state.plantKind == m_kind && brushMode
        && GameState::shared()->getPlayerMode() == PlayerMode::Builder && !GameUISystem::shared()->isNeedShowWindow()
        && world->getCurrentState() == GAME_STATE_RUNNING && terrain && world->vegetation()
        && BuilderPicking::pickTerrain(*terrain, cursor, ground))
        extendStroke(ground, *terrain, *world->vegetation());
    else
        endStroke();
}

void VegetationEditingController::updatePreview(const EditorState& state)
{
    auto* world = GameWorld::shared();
    auto* plants = world->vegetation();
    auto* terrain = world->getTerrainEditSystem();
    if (!plants)
    {
        endStroke();
        return;
    }
    auto* root = world->getMainRoot();
    vec3 ground;
    const bool hover = state.module == EditorModuleId::Vegetation && world->getCurrentState() == GAME_STATE_RUNNING
        && terrain && root && BuilderPicking::pickTerrain(*terrain, Engine::shared()->getMousePos(), ground);
    plants->updatePreview(state.plantKind, hover && !brushMode ? &ground : nullptr);
    if (hover && brushMode)
        TerrainBrushPreview::ensure(root, PreviewName)->updateSurfaceRing(ground, radius, *terrain);
    else if (auto* ring = TerrainBrushPreview::find(root, PreviewName))
        ring->setIsVisible(false);
    if (!hover || !brushMode || !Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_LEFT))
        endStroke();
    else if (m_painting)
        extendStroke(ground, *terrain, *plants);
}

} // namespace tzw
