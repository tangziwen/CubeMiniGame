#pragma once
#include <deque>
#include <memory>
#include "Math/vec2.h"
#include "vulkan/vulkan.h"
#include <string>
#include <vector>
#include <functional>
#include "DeviceDescriptorVK.h"
#include "Rendering/RenderFlag.h"
#include "../DevicePipeline.h"
#include "../DeviceRenderItem.h"
namespace tzw
{
class MaterialBinding;
class DeviceShaderCollectionVK;
class DeviceItemBufferPoolVK;
class DeviceTextureVK;
class DeviceRenderPassVK;

class DevicePipelineVK : public DevicePipeline
{
public:
	DevicePipelineVK();
	~DevicePipelineVK() override;
	void initCompute(DeviceShaderCollection * computeShader) override;
	void init(vec2 viewPortSize, MaterialBinding * mat, DeviceRenderPass* targetRenderPass
		,VertexLayout vertexInput, bool isSupportInstancing, VertexLayout instanceVertexInput, int colorAttachmentCount = 1,
		MaterialTechniqueType techniqueType = MaterialTechniqueType::Default) override;
	VkDescriptorSetLayout getDescriptorSetLayOut();
	VkDescriptorSetLayout getMaterialDescriptorSetLayOut();
	VkPipelineLayout getPipelineLayOut();
	VkPipeline getPipeline();
	void resetItemWiseDescritporSet() override;
	DeviceDescriptor * giveItemWiseDescriptorSet() override;
	DeviceRenderItem& getRenderItem(size_t drawIndex);
private:
	void createDescriptorPool();
	std::deque<DeviceDescriptorVK *> m_itemDescritptorSetList;
	std::vector<VkDescriptorPool> m_descriptorPoolList;
	int m_currItemWiseDescriptorSetIdx;
	size_t m_totalItemWiseDesSet;
	VkPipeline m_pipeline;
	VkPipelineLayout m_pipelineLayout;
    std::shared_ptr<DeviceShaderCollection> m_shaderOwner;
	DeviceShaderCollectionVK * m_shader;
	VertexLayout m_vertexInput;
	VkBlendFactor getBlendFactor(RenderFlag::BlendingFactor factor);
	std::vector<DeviceRenderItem> m_renderItems;
	std::vector<std::unique_ptr<DeviceItemBufferPoolVK>> m_itemBufferPools;
};


};

