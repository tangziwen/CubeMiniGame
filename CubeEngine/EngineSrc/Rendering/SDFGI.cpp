#include "SDFGI.h"

#include "BackEnd/DeviceTexture.h"
#include "Utility/log/Log.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace tzw
{
namespace
{
vec2 halfResolution(vec2 size)
{
    return vec2(std::ceil(size.x * 0.5f), std::ceil(size.y * 0.5f));
}

enum class Access
{
    Color, Depth, Read, Write, ReadWrite
};

struct Binding
{
    unsigned slot;
    RenderGraphResourceHandle resource;
    Access access;
};
}

void SDFGI::resize(RenderGraph& graph, vec2 size)
{
    for (auto history : m_history)
        if (history.isValid()) graph.resizeOwnedTexture(history, halfResolution(size));
    reset();
}

void SDFGI::resizeVolume(RenderGraph& graph, SDFGIGridSize size)
{
    if (!m_surface.isValid() || (m_uniform.grid.x == size.width && m_uniform.grid.y == size.height &&
                                 m_uniform.grid.w == size.cellSize)) return;
    for (auto volume : {m_surface, m_scratch, m_field})
        graph.resizeOwnedTexture(volume, vec2(float(size.width), float(size.height)), size.width);
    reset();
}

RenderGraphNode SDFGI::buildRenderGraph(RenderGraph& graph, RenderGraphNode scene, const Inputs& inputs,
                                       const SDFGISettings& settings, int viewIndex)
{
    static_assert(sizeof(Uniform) == 816);
    const auto grid = settings.volume.gridSize();
    const vec2 size = inputs.sceneColor->desc.size;
    const vec2 halfSize = halfResolution(size);
    const std::string prefix = "SDFGI." + std::to_string(viewIndex) + ".";
    if (!m_surface.isValid())
    {
        RenderGraphResourceDesc desc;
        desc.usage = TextureUsageEnum::SAMPLE_AND_STORAGE;
        auto create = [&](const char* name)
        {
            desc.name = prefix + name;
            auto handle = graph.createTexture(desc);
            if (!handle.isValid())
            {
                tlogError("Cannot allocate %s", desc.name.c_str());
                std::abort();
            }
            return handle;
        };
        desc.size = vec2(float(grid.width), float(grid.height));
        desc.depth = grid.width;
        desc.format = ImageFormat::R32_UInt;
        m_surface = create("Surface");
        m_scratch = create("Scratch");
        m_field = create("Distance");
        desc.size = halfSize;
        desc.depth = 1;
        desc.format = ImageFormat::RGBA16_Float;
        m_history[0] = create("IndirectA");
        m_history[1] = create("IndirectB");
    }

    const auto& view = inputs.view;
    Uniform& u = m_uniform;
    const vec3 center = settings.hasFocus && viewIndex == 0 ? settings.focus : view.cameraPosition;
    const bool resetVolume = !m_valid || m_resetIndex != settings.resetIndex;
    u.previousOrigin = u.origin;
    u.previousVP = u.vp;
    u.vp = view.viewProjection;
    u.inverseVP = view.inverseViewProjection;
    if (!settings.freeze || resetVolume)
    {
        u.origin = vec4(std::floor(center.x / grid.cellSize) - grid.width / 2,
                        std::floor(center.y / grid.cellSize) - grid.height / 2,
                        std::floor(center.z / grid.cellSize) - grid.width / 2, 0);
    }
    const bool resetHistory = resetVolume || !m_traced ||
        std::abs(u.origin.x - u.previousOrigin.x) >= grid.width ||
        std::abs(u.origin.y - u.previousOrigin.y) >= grid.height ||
        std::abs(u.origin.z - u.previousOrigin.z) >= grid.width;
    u.origin.w = resetVolume ? 1.f : 0.f;
    u.grid = vec4(float(grid.width), float(grid.height), float(grid.width), grid.cellSize);
    u.screen = vec4(size.x, size.y, halfSize.x, halfSize.y);
    u.camera = vec4(view.cameraPosition, float(m_frame % 4096));
    const size_t cascadeCount = std::min({inputs.shadows.size(), inputs.lightMatrices.size(), size_t(3)});
    for (size_t i = 0; i < cascadeCount; ++i) u.lightVP[i] = inputs.lightMatrices[i];
    u.sunDirection = vec4(view.sunDirection, float(cascadeCount));
    const size_t lightCount = std::min(inputs.pointLights.size(), size_t(8));
    u.sunColor = vec4(view.sunColor, float(lightCount));
    for (size_t i = 0; i < lightCount; ++i)
    {
        const auto& light = inputs.pointLights[i];
        u.lightPosition[i] = vec4(light.position, light.radius);
        u.lightColor[i] = vec4(light.color, 0);
    }
    u.debug = vec4(float(settings.debugView), settings.slice, settings.intensity, resetHistory ? 1.f : 0.f);
    const bool useAO = inputs.occlusion.isValid();
    u.ibl = vec4(inputs.irradiance->get<DeviceTexture>()->m_metaInfo.samplesLinearColor ? 1.f : 2.2f,
                 useAO ? 1.f : 0.f, view.iblIntensity, 0);
    u.trace = vec4(settings.maxRayDistance, float(settings.maxRaySteps), settings.historyWeight, settings.normalBias);
    u.sampling = vec4(float(settings.raysPerPixel), settings.edgeFadeDistance, 0, 0);
    m_resetIndex = settings.resetIndex;
    m_valid = false;

    auto add = [&](Pass pass, const char* entry, uint32_t x, uint32_t y, uint32_t z,
                   std::vector<Binding> bindings, bool withShadows = false)
    {
        auto& shader = m_shaders[pass];
        if (!shader)
        {
            shader = graph.createComputeShader("HLSL/SDFGI.hlsl", entry);
            if (!shader)
            {
                tlogError("Cannot create SDFGI kernel %s", entry);
                std::abort();
            }
        }
        if (pass == Trace || pass == Composite)
        {
            bindings.push_back({12, inputs.irradiance, Access::Color});
            if (useAO) bindings.push_back({13, inputs.occlusion, Access::Color});
        }
        RenderGraphPassDesc accesses;
        for (const Binding& b : bindings)
        {
            switch (b.access)
            {
            case Access::Color: accesses.readColor(b.resource); break;
            case Access::Depth: accesses.readDepth(b.resource); break;
            case Access::Read: accesses.readStorageImage(b.resource); break;
            case Access::Write: accesses.writeStorageImage(b.resource); break;
            case Access::ReadWrite: accesses.readWriteStorageImage(b.resource); break;
            }
        }
        std::vector<RenderGraphResourceHandle> shadows;
        if (withShadows)
        {
            for (size_t i = 0; i < cascadeCount; ++i)
            {
                accesses.readDepth(inputs.shadows[i]);
                shadows.push_back(inputs.shadows[i]);
            }
            if (cascadeCount == 0 && pass == Visualize) accesses.readDepth(inputs.depth);
            shadows.resize(3, cascadeCount ? inputs.shadows[0] : inputs.depth);
        }
        RenderGraphComputePassDesc desc;
        desc.name = prefix + entry;
        desc.shaderCollection = shader;
        desc.resourceAccesses = accesses.resourceAccesses;
        // The AO texture binding is statically present even with HBAO off. Both passes already read the normal.
        if ((pass == Trace || pass == Composite) && !useAO)
            bindings.push_back({13, inputs.normal, Access::Color});
        scene = graph.addComputeNode(desc, [this, bindings, shadows, x, y, z](RenderGraphPassContext& context)
        {
            if (!context.bindMaterialUniform(0, &m_uniform, sizeof(m_uniform)))
            {
                tlogError("Cannot bind SDFGI frame uniform");
                std::abort();
            }
            for (const Binding& b : bindings)
            {
                if (b.access == Access::Color || b.access == Access::Depth)
                    context.bindTexture(b.slot, b.resource);
                else
                    context.bindStorageImage(b.slot, b.resource);
            }
            if (!shadows.empty()) context.bindTextures(5, shadows);
            context.bindSinglePipelineDescriptorCompute();
            context.dispatch(x, y, z);
        }).dependsOn(scene);
    };

    const uint32_t fullX = (uint32_t(size.x) + 7) / 8, fullY = (uint32_t(size.y) + 7) / 8;
    const uint32_t halfX = (uint32_t(halfSize.x) + 7) / 8, halfY = (uint32_t(halfSize.y) + 7) / 8;
    if (!settings.freeze || resetVolume)
    {
        const uint32_t X = (grid.width + 7) / 8, Y = (grid.height + 3) / 4, Z = X;
        add(ClearKeys, "ClearKeys", X, Y, Z, {{7, m_scratch, Access::Write}});
        add(Inject, "Inject", fullX, fullY, 1, {{1, inputs.depth, Access::Depth}, {7, m_scratch, Access::ReadWrite}});
        add(Resolve, "Resolve", X, Y, Z, {{1, inputs.depth, Access::Depth}, {2, inputs.baseColor, Access::Color},
            {3, inputs.normal, Access::Color}, {4, inputs.mix, Access::Color},
            {6, m_surface, resetVolume ? Access::Write : Access::ReadWrite}, {7, m_scratch, Access::Read}});
        add(DistanceX, "DistanceX", X, Y, Z, {{6, m_surface, Access::Read}, {8, m_field, Access::Write}});
        add(DistanceY, "DistanceY", X, Y, Z, {{8, m_field, Access::Read}, {7, m_scratch, Access::Write}});
        add(DistanceZ, "DistanceZ", X, Y, Z, {{6, m_surface, Access::Read}, {7, m_scratch, Access::Read},
            {8, m_field, Access::Write}});
    }

    m_traced = settings.debugView == SDFGIDebugView::None || settings.debugView == SDFGIDebugView::Indirect;
    if (m_traced)
    {
        auto prev = m_history[m_frame % 2];
        auto curr = m_history[1 - m_frame % 2];
        if (resetHistory)
            add(ClearHistory, "ClearHistory", halfX, halfY, 1, {{9, prev, Access::Write}});
        add(Trace, "Trace", halfX, halfY, 1, {{1, inputs.depth, Access::Depth}, {3, inputs.normal, Access::Color},
            {6, m_surface, Access::Read}, {8, m_field, Access::Read}, {9, prev, Access::Read}, {10, curr, Access::Write}}, true);
        add(Composite, "Composite", fullX, fullY, 1, {{1, inputs.depth, Access::Depth}, {2, inputs.baseColor, Access::Color},
            {3, inputs.normal, Access::Color}, {4, inputs.mix, Access::Color}, {10, curr, Access::Read},
            {11, inputs.sceneColor, Access::ReadWrite}});
    }
    else
    {
        add(Visualize, "Visualize", fullX, fullY, 1, {{6, m_surface, Access::Read}, {8, m_field, Access::Read},
            {11, inputs.sceneColor, Access::Write}}, true);
    }
    return scene.withOutput(inputs.sceneColor).withOutput("sceneColor", inputs.sceneColor);
}

void SDFGI::onGraphExecuted()
{
    ++m_frame;
    m_valid = true;
}
}
