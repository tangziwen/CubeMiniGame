#pragma once

#include "Rendering/RenderGraph.h"
#include "Rendering/RenderSettings.h"
#include "Rendering/RenderViewData.h"
#include <vector>

namespace tzw
{
class SDFGI
{
public:
    struct Inputs
    {
        RenderGraphResourceHandle depth, baseColor, normal, mix, sceneColor;
        RenderGraphResourceHandle irradiance, occlusion;
        const RenderViewData& view;
        const std::vector<RenderGraphResourceHandle>& shadows;
        const std::vector<Matrix44>& lightMatrices;
        const std::vector<PointLightRenderProxy>& pointLights;
    };

    void resize(RenderGraph& graph, vec2 size);
    void resizeVolume(RenderGraph& graph, SDFGIGridSize size);
    void reset() { m_valid = false; }
    RenderGraphNode buildRenderGraph(RenderGraph& graph, RenderGraphNode scene, const Inputs& inputs,
                                     const SDFGISettings& settings, int viewIndex);
    void onGraphExecuted();

private:
    enum Pass
    {
        ClearKeys, Inject, Resolve, DistanceX, DistanceY, DistanceZ, ClearHistory,
        Trace, Composite, Visualize, Count
    };

    struct Uniform
    {
        Matrix44 vp, inverseVP, previousVP;
        Matrix44 lightVP[3];
        vec4 origin, previousOrigin, grid, screen;
        vec4 camera, sunDirection, sunColor, debug;
        vec4 lightPosition[8], lightColor[8];
        vec4 ibl, trace, sampling;
    };

    DeviceShaderCollection* m_shaders[Count] = {};
    RenderGraphResourceHandle m_surface, m_scratch, m_field, m_history[2];
    Uniform m_uniform = {};
    bool m_valid = false;
    bool m_traced = false;
    unsigned m_frame = 0;
    unsigned m_resetIndex = 0;
};
}
