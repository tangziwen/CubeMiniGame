#pragma once
#include "../DeviceMaterial.h"
#include "vulkan/vulkan.h"
#include <string>
#include <memory>
#include "DeviceDescriptorVK.h"
namespace tzw
{
class DeviceShaderCollectionVK;
class MaterialInstance;
class DeviceMaterialVK: public DeviceMaterial
{
public:
	DeviceMaterialVK();
	~DeviceMaterialVK() override;
	virtual void init(MaterialBinding* material, MaterialTechniqueType techniqueType = MaterialTechniqueType::Default) override;
	virtual void initCompute(DeviceShaderCollection * shader) override;
	virtual DeviceDescriptor * getMaterialDescriptorSet() override;
	virtual void updateUniform() override;
	virtual void updateMaterialDescriptorSet() override;
	virtual void updateUniformSingle(std::string name, void * buff, size_t size) override;
private:
    std::shared_ptr<MaterialInstance> m_instanceOwner;
	void createMaterialDescriptorPool();
	void createMaterialUniformBuffer();
	void createMaterialDescriptorSet();
	DeviceDescriptorVK * m_materialDescripotrSet = nullptr;
	VkDescriptorPool m_materialDescriptorPool = VK_NULL_HANDLE;
	VkBuffer m_matUniformBuffer = VK_NULL_HANDLE;
	VkDeviceMemory m_matUniformBufferMemory = VK_NULL_HANDLE;
    std::shared_ptr<DeviceShaderCollection> m_shaderOwner;
	DeviceShaderCollectionVK * m_shader = nullptr;
};


};

