#include "HiZ.h"

#include "DrawableRenderProxy.h"
#include "Utility/log/Log.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace tzw
{
namespace
{
constexpr uint32_t TILE_SIZE = 16;
constexpr unsigned OCCLUSION_DELAY = 2;
constexpr float DEPTH_BIAS = 0.00001f;
}

void HiZ::reset()
{
    m_valid = false;
    m_readback.discard();
    m_history.clear();
}

void HiZ::resize(RenderGraph& graph, vec2 size)
{
    reset();
    m_size = size;
    m_levels.clear();
    uint32_t width = std::max(1u, (uint32_t(size.x) + TILE_SIZE - 1) / TILE_SIZE);
    uint32_t height = std::max(1u, (uint32_t(size.y) + TILE_SIZE - 1) / TILE_SIZE);
    uint32_t rows = 0;
    // Vertical strips share a single transfer and a single sampled descriptor.
    for (;;)
    {
        m_levels.push_back({width, height, rows});
        rows += height;
        if (width == 1 && height == 1) break;
        width = (width + 1) / 2;
        height = (height + 1) / 2;
    }
    if (m_texture.isValid()) graph.resizeOwnedTexture(m_texture, vec2(float(m_levels.front().width), float(rows)));
}

void HiZ::beginFrame(const RenderViewData& view, bool culling)
{
    ++m_frame;
    const float motion = view.cameraPosition.distance(m_previous.cameraPosition);
    const auto& a = view.cameraInfo;
    const auto& b = m_previous.cameraInfo;
    if (!culling || !m_readback.isReady() || motion > 0.25f || view.cameraDirection.distance(m_previous.cameraDirection) > 0.15f ||
        a.x != b.x || a.y != b.y || a.z != b.z || a.w != b.w)
    {
        reset();
        return;
    }
    // The previous submission fence has completed before the next frame is handed off.
    m_depths.resize(m_readback.byteSize() / sizeof(float));
    m_valid = m_readback.copyTo(m_depths.data(), m_depths.size() * sizeof(float));
    m_readback.discard();
    if (!m_valid)
    {
        tlogError("Cannot read the previous Hi-Z pyramid");
        reset();
        return;
    }
    m_padding = 2.f + motion * m_size.x * 0.25f;
    for (auto it = m_history.begin(); it != m_history.end();)
    {
        if (it->second.lastFrame + 1 != m_frame || it->second.proxy.expired()) it = m_history.erase(it);
        else ++it;
    }
}

bool HiZ::shouldCull(const std::shared_ptr<DrawableRenderProxy>& proxy)
{
    return shouldCull(proxy, proxy->state.bounds);
}

bool HiZ::shouldCull(const std::shared_ptr<const FoliageCluster>& cluster)
{
    return shouldCull(cluster, cluster->bounds);
}

bool HiZ::shouldCull(const std::shared_ptr<const void>& proxy, const AABB& bounds)
{
    if (!m_valid) return false;
    if (!isOccluded(bounds))
    {
        m_history.erase(proxy.get());
        return false;
    }
    auto& entry = m_history[proxy.get()];
    if (entry.lastFrame != m_frame)
    {
        entry.proxy = proxy;
        entry.lastFrame = m_frame;
        if (entry.ticks <= OCCLUSION_DELAY) ++entry.ticks;
    }
    return entry.ticks > OCCLUSION_DELAY;
}

bool HiZ::isOccluded(const AABB& bounds) const
{
    const vec3 lo = bounds.min(), hi = bounds.max();
    if (lo.x > hi.x || lo.y > hi.y || lo.z > hi.z) return false;
    float left = m_size.x, top = m_size.y, right = 0, bottom = 0, nearest = 1;
    for (int i = 0; i < 8; ++i)
    {
        const vec4 p = m_previous.viewProjection * vec4(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y,
                                                       i & 4 ? hi.z : lo.z, 1);
        if (!(p.w > 0 && p.z > 0 && p.z < p.w && std::abs(p.x) < p.w && std::abs(p.y) < p.w)) return false;
        const float x = (p.x / p.w * 0.5f + 0.5f) * m_size.x;
        const float y = (p.y / p.w * 0.5f + 0.5f) * m_size.y;
        left = std::min(left, x);
        top = std::min(top, y);
        right = std::max(right, x);
        bottom = std::max(bottom, y);
        nearest = std::min(nearest, p.z / p.w);
    }
    // Keep the entire footprint, including the jitter/motion margin, inside the old viewport.
    left -= m_padding;
    top -= m_padding;
    right += m_padding;
    bottom += m_padding;
    if (left < 0 || top < 0 || right >= m_size.x || bottom >= m_size.y) return false;
    uint32_t x0 = uint32_t(left) / TILE_SIZE, x1 = uint32_t(right) / TILE_SIZE;
    uint32_t y0 = uint32_t(top) / TILE_SIZE, y1 = uint32_t(bottom) / TILE_SIZE;
    size_t level = 0;
    while (x1 - x0 >= 4 || y1 - y0 >= 4)
    {
        ++level;
        x0 >>= 1;
        x1 >>= 1;
        y0 >>= 1;
        y1 >>= 1;
    }
    for (uint32_t y = y0; y <= y1; ++y)
    {
        const size_t row = (m_levels[level].y + y) * m_levels.front().width;
        for (uint32_t x = x0; x <= x1; ++x)
            if (!(nearest > m_depths[row + x] + DEPTH_BIAS)) return false;
    }
    return true;
}

RenderGraphNode HiZ::buildRenderGraph(RenderGraph& graph, RenderGraphNode gBuffer, int viewIndex,
                                     const RenderViewData& view, bool readback)
{
    const auto depth = gBuffer.output("depth");
    const std::string prefix = "HiZ." + std::to_string(viewIndex) + ".";
    if (!m_texture.isValid())
    {
        resize(graph, depth->desc.size);
        RenderGraphResourceDesc desc;
        desc.name = prefix + "Pyramid";
        desc.size = vec2(float(m_levels.front().width), float(m_levels.back().y + m_levels.back().height));
        desc.usage = TextureUsageEnum::SAMPLE_AND_STORAGE;
        desc.format = ImageFormat::R32_UInt;
        m_texture = graph.createTexture(desc);
        m_buildTiles = graph.createComputeShader("HLSL/HiZ.hlsl", "BuildTiles");
        m_reduce = graph.createComputeShader("HLSL/HiZ.hlsl", "Reduce");
        if (!m_texture.isValid() || !m_buildTiles || !m_reduce)
            throw std::runtime_error("Cannot create Hi-Z texture or compute shaders");
    }
    RenderGraphNode node = gBuffer;
    Level source{uint32_t(m_size.x), uint32_t(m_size.y), 0};
    for (size_t i = 0; i < m_levels.size(); ++i)
    {
        const Level target = m_levels[i];
        const bool first = i == 0;
        RenderGraphPassDesc accesses;
        if (first) accesses.readDepth(depth).writeStorageImage(m_texture);
        else accesses.readWriteStorageImage(m_texture);
        RenderGraphComputePassDesc pass;
        pass.name = prefix + std::to_string(i);
        pass.shaderCollection = first ? m_buildTiles : m_reduce;
        pass.resourceAccesses = accesses.resourceAccesses;
        node = graph.addComputeNode(pass, [this, depth, source, target, first](RenderGraphPassContext& context)
        {
            const uint32_t reduction[] = {source.width, source.height, source.y, target.y};
            if (!context.bindMaterialUniform(0, reduction, sizeof(reduction)))
                throw std::runtime_error("Cannot bind Hi-Z reduction parameters");
            if (first) context.bindTexture(1, depth);
            context.bindStorageImage(2, m_texture);
            context.bindSinglePipelineDescriptorCompute();
            if (first) context.dispatch(target.width, target.height, 1);
            else context.dispatch((target.width + 7) / 8, (target.height + 7) / 8, 1);
        }).dependsOn(node);
        source = target;
        if (!readback && !first) break;
    }
    if (!readback) return node;

    m_previous = view;
    return graph.addReadbackNode(prefix + "Readback", m_texture, m_readback).dependsOn(node);
}
}
