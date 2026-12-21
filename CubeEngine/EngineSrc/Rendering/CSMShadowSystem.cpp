#include "CSMShadowSystem.h"

#include "3D/ShadowMap/ShadowMap.h"
#include "ShadowView.h"
#include <algorithm>
#include <iterator>

namespace tzw
{
CSMShadowSystem::CSMShadowSystem()
{
	for(int i = 0; i < SHADOWMAP_CASCADE_NUM; i++)
	{
		m_shadowViews[i] = nullptr;
	}
}

void CSMShadowSystem::init(RenderGraph& graph)
{
	for(int i = 0; i < SHADOWMAP_CASCADE_NUM; i++)
	{
		m_shadowViews[i] = new ShadowView(graph, i);
		m_shadowViews[i]->init();
	}
}

void CSMShadowSystem::collect(DrawableFrame& frame)
{
	ShadowMap::shared()->calculateProjectionMatrix();
	for(int i = 0; i < SHADOWMAP_CASCADE_NUM; i++)
	{
		m_shadowViews[i]->collectFrame(frame);
	}
}

std::vector<RenderGraphNode> CSMShadowSystem::buildRenderGraph()
{
    // A cascade can contain only proxy draws, so resolve before the empty test.
    for (auto* view : m_shadowViews) view->resolveProxyDraws();
	// Lighting already handles zero cascades. Keep the full array when any
	// cascade has casters so texture indices still match the light matrices.
	if (std::all_of(std::begin(m_shadowViews), std::end(m_shadowViews),
		[](ShadowView* view) { return view->renderQueue()->getList().empty(); }))
		return {};

	std::vector<RenderGraphNode> nodes;
	for(auto view : m_shadowViews)
	{
		nodes.emplace_back(view->buildRenderGraph());
	}
	return nodes;
}
}
