#pragma once

#include "Rendering/RenderQueues.h"

namespace tzw
{
class DeviceRenderCommand;
class DeviceTexture;
class MaterialInstance;
class RenderGraphPassContext;

class OutlinePass
{
public:
	void init();
    void captureOutlineState(RenderQueue* sourceQueue);
    void collect(RenderQueue* sourceQueue);
    bool hasCollectedCommands() const;
	void executeMask(RenderGraphPassContext& graphContext);
	void executeComposite(RenderGraphPassContext& graphContext, DeviceTexture* sceneColor,
		DeviceTexture* maskColor, DeviceTexture* maskDepth, DeviceTexture* sceneDepth);
	MaterialInstance* maskMaterial() const;
	MaterialInstance* compositeMaterial() const;

private:

	MaterialInstance* m_maskMaterial = nullptr;
	MaterialInstance* m_compositeMaterial = nullptr;
	RenderQueue m_outlineQueue;
};
}
