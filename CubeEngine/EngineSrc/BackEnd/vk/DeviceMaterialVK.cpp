#include <cstdint>
#include "gli/gli.hpp"
#include "DeviceMaterialVK.h"
#include "Technique/MaterialInstance.h"
#include "DeviceShaderCollectionVK.h"
#include "../VkRenderBackEnd.h"
#include "Engine/Engine.h"
#include "Scene/SceneMgr.h"
#include "DeviceTextureVK.h"
#include <unordered_map>
namespace tzw
{

    // Each material set has at most one reflected constant buffer. Its variable
    // name is local to the shader. The material binds parameters by member name.
    static DeviceShaderBindingInfo* findMaterialUniform(DeviceShaderCollectionVK* shader)
    {
        auto& sets = shader->getSetInfo();
        auto material = sets.find(MATERIAL_DESCRIPTOR_SET_ID);
        if (material == sets.end()) return nullptr;
        DeviceShaderBindingInfo* result = nullptr;
        for (DeviceShaderBindingInfo& info : material->second)
        {
            if (info.type != DeviceShaderBindingType::Uniform) continue;
            if (result)
            {
                fprintf(stderr, "Multiple material constant buffers: %s and %s\n", result->name.c_str(), info.name.c_str());
                abort();
            }
            result = &info;
        }
        return result;
    }

	DeviceMaterialVK::DeviceMaterialVK()
	{

	}

	DeviceMaterialVK::~DeviceMaterialVK()
	{
		delete m_materialDescripotrSet;
		auto device = VKRenderBackEnd::shared()->getDevice();
		if(m_matUniformBuffer != VK_NULL_HANDLE)
		{
			vkDestroyBuffer(device, m_matUniformBuffer, nullptr);
		}
		if(m_matUniformBufferMemory != VK_NULL_HANDLE)
		{
			vkFreeMemory(device, m_matUniformBufferMemory, nullptr);
		}
		if(m_materialDescriptorPool != VK_NULL_HANDLE)
		{
			vkDestroyDescriptorPool(device, m_materialDescriptorPool, nullptr);
		}
	}

    void DeviceMaterialVK::init(MaterialBinding* material, MaterialTechniqueType techniqueType)
    {
		m_mat = material;
        // Stage descriptor caches can outlive a model which owned this instance.
        if(auto* instance = dynamic_cast<MaterialInstance*>(material))
            m_instanceOwner = instance->weak_from_this().lock();
        m_shadingParams = material->getShadingParams();
        auto& technique = material->getMaterial()->getTechnique(techniqueType);
        DeviceShaderCollectionVK * shader = static_cast<DeviceShaderCollectionVK *>(technique.m_program->getDeviceShader());
        m_shader = shader;

        //create material descriptor pool
        createMaterialDescriptorPool();
        createMaterialDescriptorSet();
        createMaterialUniformBuffer();

        updateMaterialDescriptorSet();//only update once
        updateUniform();

    }

    void DeviceMaterialVK::initCompute(DeviceShaderCollection* shader)
    {
        DeviceShaderCollectionVK * computeShaderCollection = static_cast<DeviceShaderCollectionVK *>(shader);
        m_shader = computeShaderCollection;
        //create material descriptor pool
        createMaterialDescriptorPool();
        createMaterialDescriptorSet();
        createMaterialUniformBuffer();

        updateMaterialDescriptorSet();//only update once
    }

	DeviceDescriptor* DeviceMaterialVK::getMaterialDescriptorSet()
	{
		return m_materialDescripotrSet;
	}

	void DeviceMaterialVK::updateUniform()
	{
        auto viewCamera = m_viewCamera ? m_viewCamera : (g_GetCurrScene() ? g_GetCurrScene()->defaultCamera() : nullptr);
        DeviceShaderBindingInfo* uniform = findMaterialUniform(m_shader);
        if (!uniform) return;
        DeviceShaderBindingInfo& materialUniformBufferInfo = *uniform;
        //update material parameter
        void* data;
        //copy new data
        vkMapMemory(VKRenderBackEnd::shared()->getDevice(), m_matUniformBufferMemory, 0, materialUniformBufferInfo.size, 0, &data);

        for(int idx = 0; idx < materialUniformBufferInfo.m_member.size(); idx++)
        {
            auto & blockMember = materialUniformBufferInfo.m_member[idx];
            const auto* var = m_shadingParams ? m_shadingParams->findVar(blockMember.name) : nullptr;
            if(var)
            {
                void * offsetDst = (char *)data + blockMember.offset;
                switch(var->type)
                {
                    case TechniqueVar::Type::Vec4:
                    {
                        memcpy(offsetDst, &(var->data.rawData.v4), blockMember.size);
                        break;
                    }
                    case TechniqueVar::Type::Float:
                    {

                        memcpy(offsetDst, &(var->data.rawData.f), blockMember.size);

                        break;
                    }
                    case TechniqueVar::Type::Integer:
                    {
                        memcpy(offsetDst, &(var->data.rawData.i), blockMember.size);
                        break;
                    }
                    case TechniqueVar::Type::Matrix:
                    {
                        memcpy(offsetDst, &(var->data.rawData.m), blockMember.size);
                        break;
                    }
                    case TechniqueVar::Type::Vec2:
                    {
                        memcpy(offsetDst, &(var->data.rawData.v2), blockMember.size);
                        break;
                    }
                    case TechniqueVar::Type::Vec3:
                    {
                        memcpy(offsetDst, &(var->data.rawData.v3), blockMember.size);
                        break;
                    }
                    case TechniqueVar::Type::Semantic:
                    {
                        switch(var->semantic)
                        {
		                    case TechniqueVar::SemanticType::NO_SEMANTIC: break;
                            case TechniqueVar::SemanticType::WIN_SIZE:
		                    {
                                vec2 winSize = m_viewSize.x > 0 && m_viewSize.y > 0 ? m_viewSize : Engine::shared()->winSize();
                                memcpy(offsetDst, &winSize, blockMember.size);
                            }
		                    break;
		                    case TechniqueVar::SemanticType::ModelViewProj: break;
		                    case TechniqueVar::SemanticType::Model: break;
		                    case TechniqueVar::SemanticType::View: break;
		                    case TechniqueVar::SemanticType::Project: break;
		                    case TechniqueVar::SemanticType::InvertedProj: break;
		                    case TechniqueVar::SemanticType::CamPos:
		                    {
                                if(viewCamera)
                                {
                                    vec3 worldPos = viewCamera->getWorldPos();
                                    memcpy(offsetDst, &worldPos, blockMember.size);
                                }

		                    }
		                    break;
                            case TechniqueVar::SemanticType::InvertedViewProj:
		                    {
                                if(viewCamera)
                                {
			                        auto cam = viewCamera;
                                    auto invertedMat = cam->getViewProjectionMatrix().inverted();
                                    memcpy(offsetDst, invertedMat.data(), blockMember.size);
                                }

                            }
		                    break;
		                    case TechniqueVar::SemanticType::CamDir:
		                    {
                                if(viewCamera)
                                {
                                    vec3 camDir = viewCamera->getForward();
                                    memcpy(offsetDst, &camDir, blockMember.size);
                                }
		                    }
		                    break;
		                    case TechniqueVar::SemanticType::SunDirection:
		                    {
                                if(g_GetCurrScene())
                                {
                                    auto dirLight = g_GetCurrScene()->getDirectionLight();
                                    vec3 sunDir = dirLight->dir();
                                    memcpy(offsetDst, &sunDir, blockMember.size);
                                }
		                    }
		                    break;
		                    case TechniqueVar::SemanticType::SunColor:
		                    {
                                if(g_GetCurrScene())
                                {
                                    auto dirLight = g_GetCurrScene()->getDirectionLight();
                                    vec3 sunColor = dirLight->getLightColor() * dirLight->intensity();
                                    memcpy(offsetDst, &sunColor, blockMember.size);
                                }
		                    }
		                    break;
						    case TechniqueVar::SemanticType::CamInfo:
						    {
                                if(viewCamera)
                                {
							    auto cam = viewCamera;
							    vec4 camInfo(cam->getNear(), cam->getFar(), cam->getFov(), cam->getAspect());
        					    memcpy(offsetDst, &camInfo, blockMember.size);
                                }
				            }
						    break;
		                    default:
                                break;
                        }
                    }
                    break;
                }
            }
        }

         vkUnmapMemory(VKRenderBackEnd::shared()->getDevice(), m_matUniformBufferMemory);
	}

    void DeviceMaterialVK::updateMaterialDescriptorSet()
    {
        DeviceShaderCollectionVK * shader = static_cast<DeviceShaderCollectionVK *>(m_shader);
        const auto& setInfo = shader->getSetInfo();
        auto matDescIter = setInfo.find(0);
        if(matDescIter == setInfo.end())
        {
        
            return;
        }
        auto & matDescSet = matDescIter->second;


        for(auto& i :matDescSet)
        {
            switch(i.type)
            {
                case DeviceShaderBindingType::Uniform:
                {
                    //update materials uniform buffer
                    VkDescriptorBufferInfo bufferInfo{};
                    bufferInfo.buffer = m_matUniformBuffer;
                    bufferInfo.offset = 0;
                    bufferInfo.range = i.size;

                    VkWriteDescriptorSet writeSet{};
                    writeSet.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                    writeSet.dstSet = m_materialDescripotrSet->getDescSet();
                    writeSet.dstBinding = i.binding;
                    writeSet.dstArrayElement = 0;
                    writeSet.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                    writeSet.descriptorCount = 1;
                    writeSet.pBufferInfo = &bufferInfo;
                    vkUpdateDescriptorSets(VKRenderBackEnd::shared()->getDevice(), 1, &writeSet, 0, nullptr);
                }
                break;
                case DeviceShaderBindingType::SampledImage:
                {
                    const auto* var = m_shadingParams ? m_shadingParams->findVar(i.name) : nullptr;
                    if(var)
                    {
                        assert(var->type == TechniqueVar::Type::Texture);
                        auto tex = var->data.rawData.texInfo.tex;
                        m_materialDescripotrSet->updateDescriptorByBinding(i.binding, static_cast<DeviceTextureVK *>(tex->getTextureId()));
                    }
                }
                break;
        
            }
        }
        return;
    }

    void DeviceMaterialVK::updateUniformSingle(std::string name, void* buff, size_t size)
    {
        DeviceShaderBindingInfo* uniform = findMaterialUniform(m_shader);
        if (!uniform) return;
        DeviceShaderBindingInfo& materialUniformBufferInfo = *uniform;
        const int idx = materialUniformBufferInfo.getBlockMemberIndex(name);
        if (idx < 0 || size > materialUniformBufferInfo.m_member[idx].size)
        {
            fprintf(stderr, "Invalid uniform write for %s (%zu bytes)\n", name.c_str(), size);
            abort();
        }
        void* data;
        VK_CHECK_RESULT(vkMapMemory(VKRenderBackEnd::shared()->getDevice(), m_matUniformBufferMemory,
            0, materialUniformBufferInfo.size, 0, &data));
        void* offsetDst = static_cast<char*>(data) + materialUniformBufferInfo.m_member[idx].offset;
        memcpy(offsetDst, buff, size);
        vkUnmapMemory(VKRenderBackEnd::shared()->getDevice(), m_matUniformBufferMemory);
    }

    void DeviceMaterialVK::createMaterialDescriptorPool()
    {
        unsigned uniformBuffCount = 0;
        unsigned textuerCount = 0;
        unsigned storageBufferCount = 0;
        unsigned storageImageCount = 0;
        auto& setInfo = m_shader->getSetInfo();
        for(const auto& iter : setInfo)
        {
            for(auto & locationInfo : iter.second){
        	    if(locationInfo.set != MATERIAL_DESCRIPTOR_SET_ID) continue;
                if(locationInfo.type == DeviceShaderBindingType::Uniform)
                {
                    uniformBuffCount ++;
                }
                else if(locationInfo.type == DeviceShaderBindingType::SampledImage)
                {
                    if(locationInfo.arraySize > 0)
                    {
                        textuerCount += locationInfo.arraySize;
                    }
                    else
                    {
                        textuerCount++;
                    }
                }
                if(locationInfo.type == DeviceShaderBindingType::StorageBuffer)
                {
                    storageBufferCount ++;
                }
                if(locationInfo.type == DeviceShaderBindingType::StorageImage)
                {
                    storageImageCount ++;
                }
            }
    
        }

	    std::array<VkDescriptorPoolSize, 5> poolSizes{};
	    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	    poolSizes[0].descriptorCount = std::max(1 * uniformBuffCount, (unsigned)1);

	    poolSizes[1].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
	    poolSizes[1].descriptorCount = std::max(1 * textuerCount, (unsigned)1);

	    poolSizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	    poolSizes[2].descriptorCount = std::max(1 * storageBufferCount, (unsigned)1);

	    poolSizes[3].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	    poolSizes[3].descriptorCount = std::max(1 * storageImageCount, (unsigned)1);

	    poolSizes[4].type = VK_DESCRIPTOR_TYPE_SAMPLER;
        poolSizes[4].descriptorCount = poolSizes[1].descriptorCount;

        VkDescriptorPoolCreateInfo poolInfo{};
	    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
	    poolInfo.pPoolSizes = poolSizes.data();
	    poolInfo.maxSets = 1;
        if (vkCreateDescriptorPool(VKRenderBackEnd::shared()->getDevice(), &poolInfo, nullptr, &m_materialDescriptorPool) != VK_SUCCESS) {
            abort();
        }
    }

    void DeviceMaterialVK::createMaterialUniformBuffer()
    {
        const DeviceShaderBindingInfo* uniform = findMaterialUniform(m_shader);
        if (!uniform) return;
        VKRenderBackEnd::shared()->createVKBuffer(uniform->size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            m_matUniformBuffer, m_matUniformBufferMemory);
    }

	void DeviceMaterialVK::createMaterialDescriptorSet()
	{
        //CreateDescriptor
        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = m_materialDescriptorPool;
       
        auto layout = m_shader->getMaterialDescriptorSetLayOut();
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = &layout;
        VkDescriptorSet descriptorSet;
        auto res = vkAllocateDescriptorSets(VKRenderBackEnd::shared()->getDevice(), &allocInfo, &descriptorSet);
        m_materialDescripotrSet = new DeviceDescriptorVK(descriptorSet, m_shader->getLayOutBySet(0));
        if(res!= VK_SUCCESS)
        {
            abort();
        }
        printf("create descriptor sets 33333333%p\n", m_materialDescripotrSet);
	}

}
