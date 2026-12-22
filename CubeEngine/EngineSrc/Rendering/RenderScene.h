#pragma once

#include "DrawableRenderProxy.h"
#include "Math/Frustum.h"
#include "Math/vec2.h"

namespace tzw
{
class RenderQueue;
class HiZ;

// Frozen on the main thread before camera jitter or shadow state can change.
struct DrawableView
{
    RenderViewType type = RenderViewType::Scene;
    DrawPassTypeMask passes = DrawPassType::Unset;
    Matrix44 view;
    Matrix44 projection;
    Frustum frustum;
    vec3 cameraPosition;
    AABB shadowRange;
    MaterialBinding* shadowMaterial = nullptr;
    MaterialBinding* shadowInstancedMaterial = nullptr;
    HiZ* hiZ = nullptr;
};

class RenderScene
{
public:
    void applyUpdates(DrawableFrame& frame);
    void collect(const DrawableView& view, RenderQueue& queue) const;
    void collectPointLights(const DrawableView& view, std::vector<PointLightRenderProxy>& lights) const;
    void collectUICommands(const DrawableView& view, const vec2& size, RenderQueue& queue) const;
    void clear();

private:
    void collectSceneDirectDraw(const DrawableView& view, RenderQueue& queue) const;
    void collectSceneView(const DrawableView& view, RenderQueue& queue) const;
    void collectShadowView(const DrawableView& view, RenderQueue& queue) const;
    void collectFoliage(const DrawableView& view, RenderQueue& queue) const;
    void submitDrawCmd(const DrawableRenderProxy& proxy, const DrawableView& view, RenderQueue& queue) const;
    void generateInstancedDrawCall(const DrawableView& view, RenderQueue& queue) const;

    std::vector<std::shared_ptr<DrawableRenderProxy>> m_directDrawList;
    std::vector<std::shared_ptr<DrawableRenderProxy>> m_drawables;
    std::vector<PointLightRenderProxy> m_pointLights;
    std::vector<FoliageRenderProxy> m_foliage;
    mutable vec3 m_foliageCamera;
    mutable std::vector<int8_t> m_foliageLevels;
    std::vector<GUIRenderProxy> m_gui;
};
}
