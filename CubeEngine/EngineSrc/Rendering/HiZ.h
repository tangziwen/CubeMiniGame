#pragma once

#include "BackEnd/DeviceTextureReadback.h"
#include "RenderGraph.h"
#include "RenderViewData.h"
#include <memory>
#include <unordered_map>

namespace tzw
{
struct DrawableRenderProxy;
struct FoliageCluster;

class HiZ
{
public:
    void reset();
    void resize(RenderGraph& graph, vec2 size);
    void beginFrame(const RenderViewData& view, bool culling);
    bool shouldCull(const std::shared_ptr<DrawableRenderProxy>& proxy);
    bool shouldCull(const std::shared_ptr<const FoliageCluster>& cluster);
    RenderGraphNode buildRenderGraph(RenderGraph& graph, RenderGraphNode gBuffer, int viewIndex,
                                     const RenderViewData& view, bool readback);
    RenderGraphResourceHandle texture() const { return m_texture; }

private:
    struct Level
    {
        uint32_t width, height, y;
    };
    struct History
    {
        std::weak_ptr<const void> proxy;
        uint64_t lastFrame = 0;
        unsigned ticks = 0;
    };
    bool isOccluded(const AABB& bounds) const;
    bool shouldCull(const std::shared_ptr<const void>& proxy, const AABB& bounds);
    vec2 m_size;
    std::vector<Level> m_levels;
    RenderGraphResourceHandle m_texture;
    DeviceShaderCollection* m_buildTiles = nullptr;
    DeviceShaderCollection* m_reduce = nullptr;
    DeviceTextureReadback m_readback;
    std::vector<float> m_depths;
    RenderViewData m_previous;
    bool m_valid = false;
    uint64_t m_frame = 0;
    float m_padding = 0;
    std::unordered_map<const void*, History> m_history;
};
}
