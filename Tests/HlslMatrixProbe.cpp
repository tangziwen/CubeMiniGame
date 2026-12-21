#include "BackEnd/VkRenderBackEnd.h"
#include "BackEnd/vk/DeviceShaderVK.h"
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

namespace
{
using namespace tzw;

// Run the real vertex transform as a single compute invocation so no window or swapchain is needed.
const char* probe = R"(
RWStructuredBuffer<float4> results : register(u1);

[numthreads(1, 1, 1)]
void CSMain()
{
    VSInput v = (VSInput)0;
    v.inPosition = float3(2, -3, 5);
    v.inColor = float4(1, 1, 1, 1);
    v.instanceColumn0 = results[0];
    v.instanceColumn1 = results[1];
    v.instanceColumn2 = results[2];
    v.instanceColumn3 = results[3];
    VSOutput o = VSMain(v);
    results[4] = o.position;
    results[5] = mul(t_ObjectUniform.projection, mul(t_ObjectUniform.view,
        mul(t_ObjectUniform.TU_mMatrix, float4(v.inPosition, 1))));
    results[6] = o.fragColor;
}
)";

bool compare(const char* label, const vec4& expected, const vec4& actual)
{
    std::cout << label << " CPU " << expected.x << ' ' << expected.y << ' ' << expected.z << ' ' << expected.w
        << " GPU " << actual.x << ' ' << actual.y << ' ' << actual.z << ' ' << actual.w << '\n';
    return std::abs(actual.x - expected.x) < 0.0001f && std::abs(actual.y - expected.y) < 0.0001f &&
        std::abs(actual.z - expected.z) < 0.0001f && std::abs(actual.w - expected.w) < 0.0001f;
}
}

// Opt in with HlslTests <shader directory> --gpu. CPU-only CTest runs need no Vulkan device.
int runHlslMatrixProbe(const std::filesystem::path& directory)
{
    std::ifstream file(directory / "GeometryPass_v.hlsl");
    std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    source = "#define FLAG_EnableInstanced 1\n" + source + probe;
    DeviceShaderVK shader;
    std::vector<uint32_t> code;
    if (!shader.compileAndReflect(source.data(), source.size(), DeviceShaderType::ComputeShader, {"matrix probe", "CSMain"}, code))
        return 1;

    VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    VkInstance instance;
    VK_CHECK_RESULT(vkCreateInstance(&instanceInfo, nullptr, &instance));
    uint32_t count = 0;
    VK_CHECK_RESULT(vkEnumeratePhysicalDevices(instance, &count, nullptr));
    std::vector<VkPhysicalDevice> devices(count);
    VK_CHECK_RESULT(vkEnumeratePhysicalDevices(instance, &count, devices.data()));
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    uint32_t family = 0;
    for (VkPhysicalDevice candidate : devices)
    {
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, families.data());
        for (family = 0; family < count; ++family)
        {
            if (families[family].queueFlags & VK_QUEUE_COMPUTE_BIT)
            {
                gpu = candidate;
                break;
            }
        }
        if (gpu) break;
    }
    if (!gpu) return 1;
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(gpu, &properties);
    std::cout << properties.deviceName << '\n';
    float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex = family;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    VkDevice device;
    VK_CHECK_RESULT(vkCreateDevice(gpu, &deviceInfo, nullptr, &device));
    VkQueue queue;
    vkGetDeviceQueue(device, family, 0, &queue);

    // Each slice begins on a separate aligned boundary.
    constexpr size_t stride = 1024;
    VkBufferCreateInfo bufferInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufferInfo.size = 3 * stride;
    bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    VkBuffer buffer;
    VK_CHECK_RESULT(vkCreateBuffer(device, &bufferInfo, nullptr, &buffer));
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device, buffer, &requirements);
    VkPhysicalDeviceMemoryProperties memoryProperties;
    vkGetPhysicalDeviceMemoryProperties(gpu, &memoryProperties);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = requirements.size;
    const unsigned flags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    for (; alloc.memoryTypeIndex < memoryProperties.memoryTypeCount; ++alloc.memoryTypeIndex)
    {
        if ((requirements.memoryTypeBits & (1u << alloc.memoryTypeIndex)) &&
            (memoryProperties.memoryTypes[alloc.memoryTypeIndex].propertyFlags & flags) == flags) break;
    }
    if (alloc.memoryTypeIndex == memoryProperties.memoryTypeCount) return 1;
    VkDeviceMemory memory;
    VK_CHECK_RESULT(vkAllocateMemory(device, &alloc, nullptr, &memory));
    VK_CHECK_RESULT(vkBindBufferMemory(device, buffer, memory, 0));
    void* mapped = nullptr;
    VK_CHECK_RESULT(vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, &mapped));

    EngineDef::isUseVulkan = true;
    ItemUniform item{};
    item.world.setScale(vec3(2, 3, 4));
    item.world.setTranslate(vec3(-1, 2, -7));
    item.view.setTranslate(vec3(2, 1, -30));
    item.projection.perspective(65, 1.4f, 0.1f, 200);
    item.wv = item.view * item.world;
    item.wvp = item.projection * item.wv;
    item.tint = vec4(0.5f, 0.25f, 1, 0.75f);
    const vec4 color(0.75f, 1, 0.5f, 0.5f);
    Matrix44 model;
    model.setTranslate(vec3(3, -2, 1));
    model.data()[4] = 0.5f;
    char* bytes = static_cast<char*>(mapped);
    std::memcpy(bytes, &color, sizeof(color));
    std::memcpy(bytes + stride, &item, sizeof(item));
    std::memcpy(bytes + 2 * stride, model.data(), sizeof(model));

    VkDescriptorSetLayoutBinding bindings[] = {
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}
    };
    VkDescriptorSetLayout layouts[2];
    for (uint32_t i = 0; i < 2; ++i)
    {
        VkDescriptorSetLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        layoutInfo.bindingCount = 2 - i;
        layoutInfo.pBindings = bindings;
        VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &layouts[i]));
    }
    VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = sizes;
    VkDescriptorPool pool;
    VK_CHECK_RESULT(vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool));
    VkDescriptorSetAllocateInfo setsInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    setsInfo.descriptorPool = pool;
    setsInfo.pSetLayouts = layouts;
    setsInfo.descriptorSetCount = 2;
    VkDescriptorSet sets[2];
    VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &setsInfo, sets));
    for (uint32_t i = 0; i < 3; ++i)
    {
        VkDescriptorBufferInfo range{buffer, i * stride, stride};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = sets[i == 1];
        write.dstBinding = i == 2 ? 1 : 0;
        write.descriptorType = bindings[write.dstBinding].descriptorType;
        write.descriptorCount = 1;
        write.pBufferInfo = &range;
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }

    VkPipelineLayoutCreateInfo pipelineLayoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pipelineLayoutInfo.setLayoutCount = 2;
    pipelineLayoutInfo.pSetLayouts = layouts;
    VkPipelineLayout layout;
    VK_CHECK_RESULT(vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &layout));
    VkShaderModuleCreateInfo moduleInfo{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    moduleInfo.codeSize = code.size() * sizeof(uint32_t);
    moduleInfo.pCode = code.data();
    VkShaderModule module;
    VK_CHECK_RESULT(vkCreateShaderModule(device, &moduleInfo, nullptr, &module));
    VkComputePipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = module;
    pipelineInfo.stage.pName = shader.getEntryPoint();
    pipelineInfo.layout = layout;
    VkPipeline pipeline;
    VK_CHECK_RESULT(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline));
    VkCommandPoolCreateInfo commands{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    commands.queueFamilyIndex = family;
    VkCommandPool commandPool;
    VK_CHECK_RESULT(vkCreateCommandPool(device, &commands, nullptr, &commandPool));
    VkCommandBufferAllocateInfo commandInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    commandInfo.commandPool = commandPool;
    commandInfo.commandBufferCount = 1;
    VkCommandBuffer command;
    VK_CHECK_RESULT(vkAllocateCommandBuffers(device, &commandInfo, &command));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    VK_CHECK_RESULT(vkBeginCommandBuffer(command, &begin));
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 2, sets, 0, nullptr);
    vkCmdDispatch(command, 1, 1, 1);
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
        0, 1, &barrier, 0, nullptr, 0, nullptr);
    VK_CHECK_RESULT(vkEndCommandBuffer(command));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &command;
    VK_CHECK_RESULT(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
    VK_CHECK_RESULT(vkQueueWaitIdle(queue));

    vec4 result[3];
    std::memcpy(result, bytes + 2 * stride + sizeof(model), sizeof(result));
    const vec4 v(2, -3, 5, 1);
    bool ok = compare("Instanced", item.wvp * (model * v), result[0]);
    ok &= compare("P * V * M", item.wvp * v, result[1]);
    ok &= compare("Color * tint", color * item.tint, result[2]);
    vkUnmapMemory(device, memory);
    vkDestroyCommandPool(device, commandPool, nullptr);
    vkDestroyPipeline(device, pipeline, nullptr);
    vkDestroyShaderModule(device, module, nullptr);
    vkDestroyPipelineLayout(device, layout, nullptr);
    vkDestroyDescriptorPool(device, pool, nullptr);
    for (VkDescriptorSetLayout set : layouts) vkDestroyDescriptorSetLayout(device, set, nullptr);
    vkDestroyBuffer(device, buffer, nullptr);
    vkFreeMemory(device, memory, nullptr);
    vkDestroyDevice(device, nullptr);
    vkDestroyInstance(instance, nullptr);
    return ok ? 0 : 1;
}
