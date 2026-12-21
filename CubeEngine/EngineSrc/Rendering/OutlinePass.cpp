#include "OutlinePass.h"

#include "BackEnd/DeviceDescriptor.h"
#include "Interface/Drawable3D.h"
#include "Rendering/RenderCommand.h"
#include "Rendering/RenderGraph.h"
#include "Technique/MaterialInstance.h"

namespace tzw
{
void OutlinePass::init()
{
	if(m_maskMaterial && m_compositeMaterial)
	{
		return;
	}
	m_maskMaterial = new MaterialInstance();
	m_maskMaterial->loadFromMaterial("OutlineMask");

	m_compositeMaterial = new MaterialInstance();
	m_compositeMaterial->loadFromMaterial("OutlineComposite");
	m_compositeMaterial->setVar("TU_outlineWidth", 2.0f);
	m_compositeMaterial->setVar("TU_depthEpsilon", 0.0005f);
}

bool OutlinePass::hasCollectedCommands() const
{
    return !m_outlineQueue.getList().empty();
}

void OutlinePass::executeMask(RenderGraphPassContext& graphContext)
{
    if (hasCollectedCommands()) graphContext.drawQueue(&m_outlineQueue);
}

void OutlinePass::executeComposite(RenderGraphPassContext& graphContext, DeviceTexture* sceneColor,
	DeviceTexture* maskColor, DeviceTexture* maskDepth, DeviceTexture* sceneDepth)
{
	auto descriptor = graphContext.materialDescriptor();
	if(!descriptor || !sceneColor || !maskColor || !maskDepth || !sceneDepth)
	{
		return;
	}
	descriptor->updateDescriptorByBinding(1, sceneColor);
	descriptor->updateDescriptorByBinding(2, maskColor);
	descriptor->updateDescriptorByBinding(3, maskDepth);
	descriptor->updateDescriptorByBinding(4, sceneDepth);
	graphContext.bindSinglePipelineDescriptor();
	graphContext.drawScreenQuad();
}

MaterialInstance* OutlinePass::maskMaterial() const
{
	return m_maskMaterial;
}

MaterialInstance* OutlinePass::compositeMaterial() const
{
	return m_compositeMaterial;
}

void OutlinePass::captureOutlineState(RenderQueue* sourceQueue)
{
    // Legacy drawables still expose a Node here. Resolve it before the handoff.
    for (auto& command : sourceQueue->getList())
    {
        if (command.batchType() != RenderCommand::RenderBatchType::Single) continue;
        auto* node = static_cast<Node*>(command.getDrawableObj());
        if (!node || node->getNodeType() != Node::NodeType::Drawable3D) continue;
        auto* drawable = static_cast<Drawable3D*>(node);
        command.setOutlineEnabled(drawable->isOutlineEnabled());
        if (command.isOutlineEnabled()) command.setOutlineColor(drawable->outlineColor());
    }
}

void OutlinePass::collect(RenderQueue* sourceQueue)
{
    m_outlineQueue.clearCommands();
    if (!sourceQueue) return;
    for (const auto& command : sourceQueue->getList())
    {
        if (!command.isOutlineEnabled()) continue;
		RenderCommand outlineCommand = command;
		outlineCommand.setMat(m_maskMaterial);
		outlineCommand.setDrawPassMask(DrawPassType::OutlineMask);
		m_outlineQueue.addRenderCommand(outlineCommand, 0);
	}
}
}
