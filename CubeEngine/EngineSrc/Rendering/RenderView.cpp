#include "RenderView.h"

#include "Base/Camera.h"

namespace tzw
{
RenderView::RenderView(RenderGraph& graph, RenderViewType viewType, int viewIndex)
	: m_viewType(viewType)
	, m_viewIndex(viewIndex)
	, m_camera(nullptr)
	, m_submitDrawPassMask(DrawPassType::Unset)
	, m_renderGraph(graph)
{
}

RenderViewType RenderView::viewType() const
{
	return m_viewType;
}

int RenderView::viewIndex() const
{
	return m_viewIndex;
}

Camera* RenderView::camera() const
{
	return m_camera;
}

RenderQueue* RenderView::renderQueue()
{
	return &m_renderQueue;
}

const RenderQueue* RenderView::renderQueue() const
{
	return &m_renderQueue;
}

DrawPassTypeMask RenderView::submitDrawPassMask() const
{
	return m_submitDrawPassMask;
}

void RenderView::setCamera(Camera* camera)
{
	m_camera = camera;
}

void RenderView::addSubmitDrawPass(DrawPassTypeMask drawPassMask)
{
	m_submitDrawPassMask |= drawPassMask;
}

void RenderView::collectProxies(const RenderScene& scene)
{
    if (m_drawableView.passes != DrawPassType::Unset)
        scene.collect(m_drawableView, m_renderQueue);
}

void RenderView::clearQueue()
{
	m_renderQueue.clearCommands();
}

void RenderView::applyCameraToCommands(Camera* camera)
{
    m_drawableView.passes = DrawPassType::Unset;
	if(!camera)
	{
		return;
	}
    m_drawableView.frustum = camera->frustum();
	applyMatricesToCommands(camera->getViewMatrix(), camera->projection());
}

void RenderView::applyMatricesToCommands(const Matrix44& viewMatrix, const Matrix44& projectMatrix)
{
    m_drawableView.type = m_viewType;
    m_drawableView.passes = m_submitDrawPassMask;
    m_drawableView.view = viewMatrix;
    m_drawableView.projection = projectMatrix;
	for(auto& command : m_renderQueue.getList())
	{
		command.m_transInfo.m_viewMatrix = viewMatrix;
		command.m_transInfo.m_projectMatrix = projectMatrix;
	}
}
}
