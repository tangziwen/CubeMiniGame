#pragma once
#include "../DeviceRenderCommand.h"
#include "vulkan/vulkan.h"
namespace tzw
{

class DeviceCommandList;
class DeviceRenderCommandVK : public DeviceRenderCommand
{
public:
	DeviceRenderCommandVK(VkCommandBuffer handle);
	void startRecord() override;
	void endRecord() override;
	bool executeCommandList(const DeviceCommandList& list);
	bool textureBarrier(const DeviceTextureBarrier& barrier) override;
	bool blitTexture(const DeviceTextureBlit& blit) override;

	VkCommandBuffer getVK()
	{
		return static_cast<VkCommandBuffer_T*>(m_handle);
	}
};


};

