#pragma once

#include "DrawableProxy.h"
#include "Math/Frustum.h"

namespace tzw
{
class RenderQueue;

// Frozen on the main thread before camera jitter or shadow state can change.
struct DrawableView
{
    RenderViewType type = RenderViewType::Scene;
    DrawPassTypeMask passes = DrawPassType::Unset;
    Matrix44 view;
    Matrix44 projection;
    Frustum frustum;
    AABB shadowRange;
    MaterialBinding* shadowMaterial = nullptr;
};

class RenderScene
{
public:
    void applyUpdates(DrawableFrame& frame);
    void collect(const DrawableView& view, RenderQueue& queue) const;
    void clear();

private:
    std::vector<std::shared_ptr<DrawableProxy>> m_drawables;
};
}
