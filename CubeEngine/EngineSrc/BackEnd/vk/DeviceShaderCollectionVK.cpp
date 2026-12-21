#include "DeviceShaderCollectionVK.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include "../VkRenderBackEnd.h"
#include "EngineSrc/Utility/log/Log.h"
#include "Base/TAssert.h"
namespace tzw{
DeviceShaderCollectionVK::~DeviceShaderCollectionVK()
{
    for(auto layout : m_descriptorSetLayouts)
    {
        if(!layout) continue;
        vkDestroyDescriptorSetLayout(VKRenderBackEnd::shared()->getDevice(), layout->getLayout(), nullptr);
        delete layout;
    }
    delete m_vsShader;
    delete m_fsShader;
    delete m_tsShader;
    delete m_teShader;
    delete m_csShader;
}

void DeviceShaderCollectionVK::addShader(const unsigned char* buff, size_t size, DeviceShaderType type, const ShaderSource& shaderSource, const ShaderDefines& defines)
{
    assert(buff);
    DeviceShaderVK * newShader = new DeviceShaderVK();
    newShader->compile(buff, size, type, shaderSource, defines);
    switch(type)
    {
    case DeviceShaderType::VertexShader:
        m_vsShader = newShader;
    break;
    case DeviceShaderType::FragmentShader:
        m_fsShader = newShader;
    break;
    case DeviceShaderType::TessControlShader:
        m_tsShader = newShader;
    break;
    case DeviceShaderType::TessEvaulateShader:
        m_teShader = newShader;
    break;
    case DeviceShaderType::ComputeShader:
        m_csShader = newShader;
    break;
    }
}

bool DeviceShaderCollectionVK::create()
{
    m_vsShader = nullptr;
    m_fsShader = nullptr;
    m_tsShader = nullptr;
    m_teShader = nullptr;
    m_csShader = nullptr;
	return true;
}

bool DeviceShaderCollectionVK::finish()
{
    createDescriptorSetLayOut();
	return true;
}

DeviceShaderVK * DeviceShaderCollectionVK::getVsModule()
{
    return m_vsShader;
}

DeviceShaderVK * DeviceShaderCollectionVK::getFsModule()
{
    return m_fsShader;
}
DeviceShaderVK * DeviceShaderCollectionVK::getCsModule()
{
    return m_csShader;
}

DeviceShaderBindingInfo DeviceShaderCollectionVK::getLocationInfo(std::string name)
{
    auto result = m_nameInfoMap.find(name);
    if(result == m_nameInfoMap.end())
    {
        tlogError("criticalError%s", name);
        abort();
    }
    return result->second;
}

bool DeviceShaderCollectionVK::hasLocationInfo(std::string name)
{
    auto result = m_nameInfoMap.find(name);
    return (result != m_nameInfoMap.end());
}

bool DeviceShaderCollectionVK::findLocationInfo(std::string name)
{
    return m_nameInfoMap.find(name)!= m_nameInfoMap.end();
}

std::unordered_map<std::string, DeviceShaderBindingInfo>& DeviceShaderCollectionVK::getNameLocationMap()
{
    return m_nameInfoMap;
}

static bool compatibleBindings(const DeviceShaderBindingInfo& a, const DeviceShaderBindingInfo& b)
{
    if (a.name != b.name || a.type != b.type || a.arraySize != b.arraySize ||
        a.size != b.size || a.m_member.size() != b.m_member.size()) return false;
    for (size_t i = 0; i < a.m_member.size(); ++i)
    {
        const BlockBufferMember& left = a.m_member[i];
        const BlockBufferMember& right = b.m_member[i];
        if (left.name != right.name || left.offset != right.offset || left.size != right.size) return false;
    }
    return true;
}

void DeviceShaderCollectionVK::mergeReflection(DeviceShader* shader)
{
    if (!shader) return;
    for (const auto& set : shader->getSetInfoMap())
    {
        std::vector<DeviceShaderBindingInfo>& bindings = m_setInfoMap[set.first];
        for (const DeviceShaderBindingInfo& info : set.second)
        {
            auto match = std::find_if(bindings.begin(), bindings.end(),
                [&info](const DeviceShaderBindingInfo& item) { return item.binding == info.binding; });
            if (match == bindings.end())
            {
                if (!m_nameInfoMap.emplace(info.name, info).second)
                {
                    fprintf(stderr, "HLSL resource %s has conflicting bindings\n", info.name.c_str());
                    abort();
                }
                bindings.push_back(info);
                continue;
            }
            if (!compatibleBindings(*match, info))
            {
                fprintf(stderr, "HLSL layout conflict in set %d binding %d (%s, %s)\n",
                    info.set, info.binding, match->name.c_str(), info.name.c_str());
                abort();
            }
            match->stageMask |= info.stageMask;
            m_nameInfoMap.at(info.name).stageMask = match->stageMask;
        }
    }
}

void DeviceShaderCollectionVK::createDescriptorSetLayOut()
{
    //merge the reflection info
    mergeReflection(m_vsShader);
    mergeReflection(m_fsShader);
    mergeReflection(m_csShader);

    // The pipeline always reserves set 0, even for a shader using only per-draw data.
    m_setInfoMap.try_emplace(MATERIAL_DESCRIPTOR_SET_ID);
    m_descriptorSetLayouts.resize(m_setInfoMap.size());

    for (const auto& set : m_setInfoMap)
    {
        const int setIndex = set.first;
        if (setIndex != MATERIAL_DESCRIPTOR_SET_ID && setIndex != OBJECT_DESCRIPTOR_SET_ID)
        {
            fprintf(stderr, "Unsupported HLSL register space %d\n", setIndex);
            abort();
        }
        DeviceDescriptorSetLayoutVK* layout = new DeviceDescriptorSetLayoutVK(setIndex);
        std::vector<VkDescriptorSetLayoutBinding> descriptorLayoutList;
        for (const DeviceShaderBindingInfo& info : set.second)
        {
            VkDescriptorSetLayoutBinding binding{};
            binding.binding = info.binding;
            switch (info.type)
            {
            case DeviceShaderBindingType::Uniform: binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; break;
            case DeviceShaderBindingType::SampledImage: binding.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; break;
            case DeviceShaderBindingType::Sampler: binding.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER; break;
            case DeviceShaderBindingType::StorageBuffer: binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; break;
            case DeviceShaderBindingType::StorageImage: binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; break;
            }
            binding.descriptorCount = info.arraySize > 0 ? info.arraySize : 1;
            if (info.stageMask & g_ShaderStageMask(DeviceShaderType::VertexShader))
                binding.stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
            if (info.stageMask & g_ShaderStageMask(DeviceShaderType::FragmentShader))
                binding.stageFlags |= VK_SHADER_STAGE_FRAGMENT_BIT;
            if (info.stageMask & g_ShaderStageMask(DeviceShaderType::ComputeShader))
                binding.stageFlags |= VK_SHADER_STAGE_COMPUTE_BIT;
            descriptorLayoutList.push_back(binding);
            layout->addBinding(info.binding, info.name);
        }
        VkDescriptorSetLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = static_cast<uint32_t>(descriptorLayoutList.size());
        layoutInfo.pBindings = descriptorLayoutList.data();
        
        VkDescriptorSetLayout outLayout;
        auto res = vkCreateDescriptorSetLayout(VKRenderBackEnd::shared()->getDevice(), &layoutInfo, nullptr, &outLayout);
        if(res != VK_SUCCESS){
        
            abort();
        }
        layout->setLayout(outLayout);
        m_descriptorSetLayouts[setIndex] = layout;

    }
}

VkDescriptorSetLayout DeviceShaderCollectionVK::getDescriptorSetLayOut()
{
    return m_descriptorSetLayouts[1]->getLayout();
}

VkDescriptorSetLayout DeviceShaderCollectionVK::getMaterialDescriptorSetLayOut()
{
    return m_descriptorSetLayouts[0]->getLayout();
}

bool DeviceShaderCollectionVK::isHavePerObjectDescriptorSetLayOut()
{
    return m_setInfoMap.find(1) != m_setInfoMap.end();
}

std::unordered_map<int, std::vector<DeviceShaderBindingInfo>>& DeviceShaderCollectionVK::getSetInfo()
{
    return m_setInfoMap;
}

DeviceDescriptorSetLayoutVK* DeviceShaderCollectionVK::getLayOutBySet(unsigned setID)
{
    return m_descriptorSetLayouts[setID];
}




}
