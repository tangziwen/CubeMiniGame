#pragma once
#include "Math/vec3.h"

namespace tzw
{
enum class GIMethod
{
    SSGI,
    SDFGI,
};

enum class SDFGIDebugView
{
    None,
    DistanceXZ,
    DistanceXY,
    Surface,
    Normal,
    Lighting,
    Steps,
    Indirect,
    VoxelCells,
};

struct SDFGIGridSize
{
    int width, height;
    float cellSize;
};

struct SDFGIVolumeSettings
{
    float horizontalRange = 50.f;
    float verticalRange = 25.f;
    float voxelsPerMeter = 4.f;
    SDFGIGridSize gridSize() const;
};

struct SDFGISettings
{
    SDFGIVolumeSettings volume;
    float maxRayDistance = 75.f;
    int maxRaySteps = 96;
    int raysPerPixel = 1;
    float historyWeight = 0.9f;
    float normalBias = 1.1f; // In voxel widths.
    float edgeFadeDistance = 1.5f;
    float intensity = 1.f;

    // Transient controls and view state.
    SDFGIDebugView debugView = SDFGIDebugView::None;
    float slice = 0.5f;
    bool freeze = false;
    unsigned resetIndex = 0;
    bool hasFocus = false;
    vec3 focus;
};

class RenderSettings
{
public:
    bool renderThreadEnabled() const;
    void setRenderThreadEnabled(bool enabled);
	bool shadowsEnabled() const;
	void setShadowsEnabled(bool enabled);
	bool aaEnabled() const;
	void setAAEnabled(bool enabled);
	bool bloomEnabled() const;
	void setBloomEnabled(bool enabled);
	bool fogEnabled() const;
	void setFogEnabled(bool enabled);
	bool ssrEnabled() const;
	void setSSREnabled(bool enabled);
    bool occlusionCullingEnabled() const { return m_occlusionCullingEnabled; }
    void setOcclusionCullingEnabled(bool enabled) { m_occlusionCullingEnabled = enabled; }
    bool needsHiZ() const { return occlusionCullingEnabled() || ssrEnabled() || ssgiEnabled(); }
    bool giEnabled() const { return m_giEnabled; }
    void setGIEnabled(bool enabled);
    GIMethod giMethod() const { return m_giMethod; }
    void setGIMethod(GIMethod method);
    bool ssgiEnabled() const { return m_giEnabled && m_giMethod == GIMethod::SSGI; }
    bool sdfgiEnabled() const { return m_giEnabled && m_giMethod == GIMethod::SDFGI; }
    SDFGISettings& sdfgi() { return m_sdfgi; }
    const SDFGISettings& sdfgi() const { return m_sdfgi; }

private:
    bool m_renderThreadEnabled = true;
	bool m_shadowsEnabled = true;
	bool m_aaEnabled = true;
	bool m_bloomEnabled = true;
	bool m_fogEnabled = true;
	bool m_ssrEnabled = true;
    bool m_occlusionCullingEnabled = true;
    bool m_giEnabled = true;
    GIMethod m_giMethod = GIMethod::SSGI;
    SDFGISettings m_sdfgi;
};
}
