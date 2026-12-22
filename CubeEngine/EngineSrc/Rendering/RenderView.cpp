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
    scene.collect(m_drawableView, m_renderQueue);
}

void RenderView::captureCamera(Camera* camera, RenderViewData& data)
{
    data = {};
    m_drawableView.passes = DrawPassType::Unset;
    if (!camera) return;

    data.cameraTransform = camera->getTransform();
    data.projection = camera->projection();
    data.cameraPosition = data.cameraTransform.getTranslation();
    const float* m = data.cameraTransform.data();
    data.cameraDirection = vec3(-m[8], -m[9], -m[10]);
    data.cameraInfo = vec4(camera->getNear(), camera->getFar(), camera->getFov(), camera->getAspect());
    captureMatrices(data.cameraTransform.inverted(), data.projection);
    data.viewProjection = data.projection * m_drawableView.view;
    data.inverseViewProjection = data.viewProjection.inverted();
    m_drawableView.cameraPosition = data.cameraPosition;
    m_drawableView.frustum = camera->frustum();
}


void RenderView::captureMatrices(const Matrix44& viewMatrix, const Matrix44& projectMatrix)
{
    m_drawableView.type = m_viewType;
    m_drawableView.passes = m_submitDrawPassMask;
    m_drawableView.view = viewMatrix;
    m_drawableView.projection = projectMatrix;
}
}
