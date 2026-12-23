#include "ShadowView.h"

#include "3D/ShadowMap/ShadowMap.h"
#include "Rendering/ImageFormat.h"
#include "Scene/SceneMgr.h"
#include "Technique/MaterialInstance.h"

namespace tzw
{
ShadowView::ShadowView(RenderGraph& graph, int cascadeIndex)
	: RenderView(graph, RenderViewType::Shadow, cascadeIndex)
	, m_cascadeIndex(cascadeIndex)
	, m_shadowMat(nullptr)
	, m_shadowInstancedMat(nullptr)
{
}

void ShadowView::init()
{
	m_shadowMat = new MaterialInstance();
	m_shadowMat->loadFromMaterial("Shadow");
	m_shadowInstancedMat = new MaterialInstance();
	m_shadowInstancedMat->loadFromMaterial("ShadowInstance");

	RenderGraphResourceDesc desc;
	desc.name = "Shadow." + std::to_string(m_cascadeIndex);
	desc.format = ImageFormat::D24_UNorm_S8_UInt;
	desc.role = TextureRoleEnum::AS_DEPTH;
	desc.size = vec2(ShadowMap::shared()->getShadowMapSize(), ShadowMap::shared()->getShadowMapSize());
	m_frameBuffer = m_renderGraph.createFrameBuffer(desc, {{ImageFormat::D24_UNorm_S8_UInt, true}},
		DeviceRenderPass::OpType::LOADCLEAR_AND_STORE, true);
	m_depth = m_renderGraph.depthAttachment(m_frameBuffer);
	addSubmitDrawPass(DrawPassType::Shadow);
}

void ShadowView::collect()
{
    auto* shadow = ShadowMap::shared();
    m_drawableView.shadowRange = shadow->getPotentialRange(m_cascadeIndex);
    m_drawableView.shadowMaterial = m_shadowMat;
    m_drawableView.shadowInstancedMaterial = m_shadowInstancedMat;
    m_drawableView.cameraPosition = g_GetCurrScene()->defaultCamera()->getWorldPos();
    alignas(16) const Matrix44 projection = shadow->getLightProjectionMatrix(m_cascadeIndex);
    captureMatrices(shadow->getLightViewMatrix(), projection);
    m_drawableView.frustum.initFrustumFromProjectMatrix(projection * m_drawableView.view);
}

RenderGraphNode ShadowView::buildRenderGraph()
{
	RenderGraphRasterPassDesc pass;
	pass.name = "CSM Cascade " + std::to_string(m_cascadeIndex);
	pass.frameBufferResource = m_frameBuffer;
	pass.drawPassMask = DrawPassType::Shadow;
	pass.consumesSceneQueue = true;
	pass.sceneQueue = renderQueue();
	RenderGraphPassDesc accesses;
	accesses.writeDepth(m_depth, RenderGraphResourceLayout::DepthRead);
	pass.resourceAccesses = accesses.resourceAccesses;
	return m_renderGraph.addRasterNode(pass, [](RenderGraphPassContext& context)
	{
		context.drawSceneQueue();
	}).withOutput("depth", m_depth);
}

int ShadowView::cascadeIndex() const
{
	return m_cascadeIndex;
}
}
