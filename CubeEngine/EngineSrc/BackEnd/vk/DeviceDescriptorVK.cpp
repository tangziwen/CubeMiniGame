#include "DeviceDescriptorVK.h"
#include "../VkRenderBackEnd.h"
#include "DeviceTextureVK.h"
#include "DeviceBufferVK.h"
#include "DeviceShaderVK.h"
namespace tzw
{
	DeviceDescriptorVK::DeviceDescriptorVK(VkDescriptorSet descSet, DeviceDescriptorSetLayoutVK * layout):
		m_descriptorSet(descSet), m_layout(layout)
	{
	}

    bool DeviceDescriptorVK::hasBinding(unsigned binding) const
    {
        return m_layout->isHaveThisBinding(binding);
    }

    void DeviceDescriptorVK::updateDescriptorByBindingAsStorageImage(int binding, DeviceTexture * texture)
    {
        DeviceTextureVK * vkTex =static_cast<DeviceTextureVK *>(texture);
        if(!m_layout->isHaveThisBinding(binding))
        {
        
            abort();
        }
        VkDescriptorImageInfo imageInfo{};
        if(vkTex->getTextureRole() == TextureRoleEnum::AS_DEPTH)
        {
            imageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;//VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;//texture->getImageLayOut();
        }
        else
        {
            imageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        
        }
        
        imageInfo.imageView = vkTex->getImageView();
        imageInfo.sampler = VK_NULL_HANDLE;//vkTex->getSampler();
        VkWriteDescriptorSet texWriteSet{};
        texWriteSet.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        texWriteSet.dstSet = m_descriptorSet;
        texWriteSet.dstBinding = binding;
        texWriteSet.dstArrayElement = 0;
        texWriteSet.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        texWriteSet.descriptorCount = 1;
        texWriteSet.pImageInfo = &imageInfo;
	    vkUpdateDescriptorSets(VKRenderBackEnd::shared()->getDevice(), 1, &texWriteSet, 0, nullptr);
    }

    void DeviceDescriptorVK::writeSampledImages(unsigned binding, const VkDescriptorImageInfo* images, uint32_t count)
    {
        if (!m_layout->isHaveThisBinding(binding) || !count)
        {
            fprintf(stderr, "Invalid sampled image binding %u in set %u (count %u)\n", binding, m_layout->getSetID(), count);
            abort();
        }

        // Vulkan ignores the sampler field for sampled images and the image fields for samplers.
        VkWriteDescriptorSet writes[2]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = m_descriptorSet;
        writes[0].dstBinding = binding;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[0].descriptorCount = count;
        writes[0].pImageInfo = images;
        writes[1] = writes[0];
        writes[1].dstBinding += DeviceShaderVK::SamplerBindingOffset;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        const uint32_t writeCount = m_layout->isHaveThisBinding(writes[1].dstBinding) ? 2 : 1;
        vkUpdateDescriptorSets(VKRenderBackEnd::shared()->getDevice(), writeCount, writes, 0, nullptr);
    }

    static VkDescriptorImageInfo sampledImageInfo(DeviceTexture* texture)
    {
        DeviceTextureVK* vkTex = static_cast<DeviceTextureVK*>(texture);
        VkDescriptorImageInfo info{};
        info.imageLayout = vkTex->getIsDepth() ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                                               : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        info.imageView = vkTex->sampledImageView();
        info.sampler = vkTex->getSampler();
        return info;
    }

    void DeviceDescriptorVK::updateDescriptorByBinding(int binding, DeviceTexture* texture)
    {
        const VkDescriptorImageInfo image = sampledImageInfo(texture);
        writeSampledImages(binding, &image, 1);
    }

    void DeviceDescriptorVK::updateDescriptorByBinding(int binding, std::vector<DeviceTexture*>& textureList)
    {
        std::vector<VkDescriptorImageInfo> images;
        images.reserve(textureList.size());
        for (DeviceTexture* texture : textureList)
        {
            images.push_back(sampledImageInfo(texture));
        }
        writeSampledImages(binding, images.data(), static_cast<uint32_t>(images.size()));
    }

    void DeviceDescriptorVK::updateDescriptorByBinding(int binding, DeviceBuffer* buffer, size_t offset, size_t range)
    {
        if(!m_layout->isHaveThisBinding(binding))
        {
        
            abort();
        }
        DeviceBufferVK * vkBuf = static_cast<DeviceBufferVK *>(buffer);
        //update descriptor
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = vkBuf->getBuffer();
        bufferInfo.offset = offset;
        bufferInfo.range = range;

        VkWriteDescriptorSet writeSet{};
        writeSet.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writeSet.pNext = nullptr;
        writeSet.dstSet = m_descriptorSet;
        writeSet.dstBinding = binding;
        writeSet.dstArrayElement = 0;
        writeSet.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writeSet.descriptorCount = 1;
        writeSet.pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(VKRenderBackEnd::shared()->getDevice(), 1, &writeSet, 0, nullptr);
    }
    void DeviceDescriptorVK::updateDescriptorByBinding(int binding, DeviceItemBuffer * itemBuff)
    {
        updateDescriptorByBinding(binding, itemBuff->m_buffer, itemBuff->m_offset, itemBuff->m_size);
    }
    bool DeviceDescriptorVK::updateUniformByBinding(int binding, const void* data, size_t size)
    {
        if(!data || size == 0 || !m_layout->isHaveThisBinding(binding)) return false;
        auto buffer = VKRenderBackEnd::shared()->getItemBufferPool()->giveMeItemBuffer(size);
        buffer.map();
        buffer.copyFrom(data, size);
        buffer.unMap();
        updateDescriptorByBinding(binding, &buffer);
        return true;
    }

    VkDescriptorSet DeviceDescriptorVK::getDescSet()
    {
        return m_descriptorSet;
    }
}