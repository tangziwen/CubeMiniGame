#include "DeviceShaderVK.h"
#include "../VkRenderBackEnd.h"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <windows.h>
#include <wrl/client.h>
#include <dxcapi.h>
#include <spirv_cross.hpp>
#include <spirv_parser.hpp>

namespace tzw
{
namespace
{
// DXC assigns consecutive locations, even for sparse semantics. Match the engine's
// vertex slots (ATTRIBUTEn) and the independently compiled stage interfaces (TEXCOORDn).
bool applyLocations(const spirv_cross::Compiler& reflection,
    const spirv_cross::SmallVector<spirv_cross::Resource>& resources,
    const std::string& prefix, std::vector<uint32_t>& code)
{
    for (const spirv_cross::Resource& resource : resources)
    {
        const std::string& name = reflection.get_name(resource.id);
        const size_t semantic = name.find_last_of("._") + 1;
        if (name.compare(semantic, prefix.size(), prefix) != 0)
        {
            fprintf(stderr, "Unexpected semantic %s\n", name.c_str());
            return false;
        }
        const char* end = name.data() + name.size();
        uint32_t location = 0;
        const auto parsed = std::from_chars(name.data() + semantic + prefix.size(), end, location);
        uint32_t offset = 0;
        if (parsed.ec != std::errc() || parsed.ptr != end ||
            !reflection.get_binary_offset_for_decoration(resource.id, spv::DecorationLocation, offset) ||
            offset >= code.size())
        {
            fprintf(stderr, "Missing location for %s\n", name.c_str());
            return false;
        }
        code[offset] = location;
    }
    return true;
}

const wchar_t* shaderProfile(DeviceShaderType type)
{
    switch (type)
    {
    case DeviceShaderType::VertexShader: return L"vs_6_0";
    case DeviceShaderType::FragmentShader: return L"ps_6_0";
    case DeviceShaderType::TessControlShader: return L"hs_6_0";
    case DeviceShaderType::TessEvaulateShader: return L"ds_6_0";
    case DeviceShaderType::ComputeShader: return L"cs_6_0";
    default: return nullptr;
    }
}
}

DeviceShaderVK::~DeviceShaderVK()
{
    if (m_rawModule)
    {
        vkDestroyShaderModule(VKRenderBackEnd::shared()->getDevice(), m_rawModule, nullptr);
    }
}

bool DeviceShaderVK::compileAndReflect(const void* source, size_t size, DeviceShaderType type,
    const ShaderSource& shaderSource, std::vector<uint32_t>& byteCode,
    const ShaderDefines& defines, ShaderDebugOptions debug)
{
    using Microsoft::WRL::ComPtr;
    const char* path = shaderSource.path.c_str();
    m_entryPoint = shaderSource.entry;
    byteCode.clear();
    m_setInfoMap.clear();
    m_nameInfoMap.clear();
    m_type = type;
    const wchar_t* profile = shaderProfile(type);
    if (!source || !size || !profile || m_entryPoint.empty())
    {
        fprintf(stderr, "Invalid HLSL source, stage or entry point for %s\n", path);
        return false;
    }

    ComPtr<IDxcCompiler3> compiler;
    HRESULT hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler));
    if (FAILED(hr))
    {
        fprintf(stderr, "DXC initialization failed for %s (0x%08lx)\n", path, hr);
        return false;
    }

    // Keep the CPU matrix convention and std140 layout. Compile only the requested entry.
    const std::wstring file = std::filesystem::u8path(shaderSource.path).wstring();
    const std::wstring entry(m_entryPoint.begin(), m_entryPoint.end());
    const std::wstring shift = std::to_wstring(SamplerBindingOffset);
    std::vector<const wchar_t*> args = {
        file.c_str(), L"-spirv", L"-fspv-target-env=vulkan1.0", L"-fvk-use-gl-layout", L"-Zpc",
        L"-fvk-s-shift", shift.c_str(), L"all",
        L"-T", profile, L"-E", entry.c_str()
    };
    m_debugName.clear();
    if (debug.enabled)
    {
        args.push_back(L"-fspv-extension=SPV_KHR_non_semantic_info");
        args.push_back(L"-fspv-debug=vulkan-with-source");
        if (debug.disableOptimization) args.push_back(L"-Od");
        m_debugName = shaderSource.path + "::" + m_entryPoint;
    }
    std::vector<std::wstring> wideDefines;
    wideDefines.reserve(defines.size());
    for (const auto& define : defines)
    {
        wideDefines.emplace_back(define.begin(), define.end());
        args.push_back(L"-D");
        args.push_back(wideDefines.back().c_str());
        if (debug.enabled) m_debugName += " [" + define + "]";
    }
    DxcBuffer buffer{source, size, DXC_CP_UTF8};
    ComPtr<IDxcResult> result;
    hr = compiler->Compile(&buffer, args.data(), static_cast<uint32_t>(args.size()), nullptr, IID_PPV_ARGS(&result));
    if (FAILED(hr))
    {
        fprintf(stderr, "DXC invocation failed for %s (0x%08lx)\n", path, hr);
        return false;
    }
    ComPtr<IDxcBlobUtf8> messages;
    result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&messages), nullptr);
    if (messages && messages->GetStringLength())
    {
        fprintf(stderr, "%s\n%s\n", path, messages->GetStringPointer());
    }
    HRESULT status = E_FAIL;
    ComPtr<IDxcBlob> code;
    if (FAILED(result->GetStatus(&status)) || FAILED(status) ||
        FAILED(result->GetResult(&code)) || !code || code->GetBufferSize() % sizeof(uint32_t))
    {
        fprintf(stderr, "HLSL compilation failed for %s (%s, 0x%08lx)\n", path, m_entryPoint.c_str(), status);
        return false;
    }
    const uint32_t* words = static_cast<const uint32_t*>(code->GetBufferPointer());
    byteCode.assign(words, words + code->GetBufferSize() / sizeof(uint32_t));

    try
    {
        spirv_cross::Parser parser(byteCode);
        parser.parse();
        auto& ir = parser.get_parsed_ir();
        if (debug.enabled)
        {
            // The bundled SPIRV-Cross stops its active-variable walk at a zero-operand
            // OpExtInst (e.g. DebugNoLine). Such instructions cannot reference a binding.
            // Skip them in the reflection IR only, keeping RenderDoc's module intact.
            ir.for_each_typed_id<spirv_cross::SPIRBlock>([](uint32_t, spirv_cross::SPIRBlock& block)
            {
                auto& ops = block.ops;
                ops.erase(std::remove_if(ops.begin(), ops.end(), [](const spirv_cross::Instruction& op)
                {
                    return op.op == spv::OpExtInst && op.length == 4;
                }), ops.end());
            });
        }
        spirv_cross::Compiler reflection(std::move(ir));
        const spirv_cross::ShaderResources resources = reflection.get_shader_resources();
        if ((type == DeviceShaderType::VertexShader &&
                (!applyLocations(reflection, resources.stage_inputs, "ATTRIBUTE", byteCode) ||
                 !applyLocations(reflection, resources.stage_outputs, "TEXCOORD", byteCode))) ||
            (type == DeviceShaderType::FragmentShader &&
                !applyLocations(reflection, resources.stage_inputs, "TEXCOORD", byteCode)))
        {
            fprintf(stderr, "Invalid HLSL interface in %s, expected ATTRIBUTEn or TEXCOORDn\n", path);
            return false;
        }
        // With -Od, DXC may retain declarations used only by other entries.
        // Filter descriptors only. Every emitted stage interface still needs its location above.
        const auto active = reflection.get_active_interface_variables();
        const auto addResource = [&](const spirv_cross::Resource& resource, DeviceShaderBindingType kind)
        {
            if (!active.count(resource.id)) return;
            DeviceShaderBindingInfo info;
            info.set = reflection.get_decoration(resource.id, spv::DecorationDescriptorSet);
            info.binding = reflection.get_decoration(resource.id, spv::DecorationBinding);
            info.type = kind;
            info.stageMask = g_ShaderStageMask(type);
            // SPIRV-Cross may return the block type name instead of the HLSL variable.
            info.name = reflection.get_name(resource.id);
            if (info.name.empty()) info.name = resource.name;
            const spirv_cross::SPIRType& resourceType = reflection.get_type(resource.type_id);
            if (!resourceType.array.empty()) info.arraySize = resourceType.array[0];
            if (kind == DeviceShaderBindingType::Uniform)
            {
                const spirv_cross::SPIRType& block = reflection.get_type(resource.base_type_id);
                info.size = reflection.get_declared_struct_size(block);
                for (uint32_t i = 0; i < block.member_types.size(); ++i)
                {
                    BlockBufferMember member{};
                    member.name = reflection.get_member_name(resource.base_type_id, i);
                    member.offset = reflection.type_struct_member_offset(block, i);
                    member.size = static_cast<uint32_t>(reflection.get_declared_struct_member_size(block, i));
                    info.m_member.push_back(member);
                }
            }
            m_nameInfoMap[info.name] = info;
            m_setInfoMap[info.set].push_back(info);
        };
        for (const auto& r : resources.uniform_buffers) addResource(r, DeviceShaderBindingType::Uniform);
        for (const auto& r : resources.separate_images) addResource(r, DeviceShaderBindingType::SampledImage);
        for (const auto& r : resources.separate_samplers) addResource(r, DeviceShaderBindingType::Sampler);
        for (const auto& r : resources.storage_buffers) addResource(r, DeviceShaderBindingType::StorageBuffer);
        for (const auto& r : resources.storage_images) addResource(r, DeviceShaderBindingType::StorageImage);
    }
    catch (const spirv_cross::CompilerError& error)
    {
        fprintf(stderr, "SPIR-V reflection failed for %s: %s\n", path, error.what());
        return false;
    }
    return true;
}

void DeviceShaderVK::compile(const unsigned char* buff, size_t size, DeviceShaderType type,
    const ShaderSource& shaderSource, const ShaderDefines& defines)
{
    const char* path = shaderSource.path.c_str();
    std::vector<uint32_t> byteCode;
    auto* backend = VKRenderBackEnd::shared();
    if (!compileAndReflect(buff, size, type, shaderSource, byteCode, defines, backend->getShaderDebugOptions())) abort();

    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = byteCode.size() * sizeof(uint32_t);
    createInfo.pCode = byteCode.data();
    VkResult result = vkCreateShaderModule(backend->getDevice(), &createInfo, nullptr, &m_rawModule);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreateShaderModule failed for %s (%d)\n", path, result);
        abort();
    }
    backend->nameDebugObject(VK_OBJECT_TYPE_SHADER_MODULE, reinterpret_cast<uint64_t>(m_rawModule), m_debugName);
}
}
