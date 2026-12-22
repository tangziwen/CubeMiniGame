#include "RenderSettings.h"
#include <algorithm>
#include <cmath>

namespace tzw
{
SDFGIGridSize SDFGIVolumeSettings::gridSize() const
{
    // A distance-transform seed stores each coordinate in eight bits.
    constexpr int limit = 256;
    const float width = std::clamp(horizontalRange, 4.f, 256.f);
    const float height = std::clamp(verticalRange, 4.f, 256.f);
    const float density = std::min(std::clamp(voxelsPerMeter, 0.25f, 16.f), limit / std::max(width, height));
    // A depth of one denotes a 2D texture in the backend.
    return {std::clamp(int(std::ceil(width * density)), 2, limit),
            std::clamp(int(std::ceil(height * density)), 2, limit), 1.f / density};
}

bool RenderSettings::renderThreadEnabled() const
{
    return m_renderThreadEnabled;
}

void RenderSettings::setRenderThreadEnabled(bool enabled)
{
    m_renderThreadEnabled = enabled;
}

bool RenderSettings::shadowsEnabled() const
{
	return m_shadowsEnabled;
}

void RenderSettings::setShadowsEnabled(bool enabled)
{
	m_shadowsEnabled = enabled;
}

bool RenderSettings::aaEnabled() const
{
	return m_aaEnabled;
}

void RenderSettings::setAAEnabled(bool enabled)
{
	m_aaEnabled = enabled;
}

bool RenderSettings::bloomEnabled() const
{
	return m_bloomEnabled;
}

void RenderSettings::setBloomEnabled(bool enabled)
{
	m_bloomEnabled = enabled;
}

bool RenderSettings::fogEnabled() const
{
	return m_fogEnabled;
}

void RenderSettings::setFogEnabled(bool enabled)
{
	m_fogEnabled = enabled;
}

bool RenderSettings::ssrEnabled() const
{
	return m_ssrEnabled;
}

void RenderSettings::setSSREnabled(bool enabled)
{
	m_ssrEnabled = enabled;
}

void RenderSettings::setGIEnabled(bool enabled)
{
    m_giEnabled = enabled;
    if (!enabled)
    {
        m_sdfgi.debugView = SDFGIDebugView::None;
        m_sdfgi.freeze = false;
    }
}

void RenderSettings::setGIMethod(GIMethod method)
{
    m_giMethod = method;
    if (method != GIMethod::SDFGI)
    {
        m_sdfgi.debugView = SDFGIDebugView::None;
        m_sdfgi.freeze = false;
    }
}
}
