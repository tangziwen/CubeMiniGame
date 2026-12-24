#include "BackEnd/VkRenderBackEnd.h"
#include "BackEnd/vk/DeviceShaderVK.h"
#include <algorithm>
#include <cstddef>
#include <set>
#include <map>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <spirv_cross.hpp>

namespace
{
using namespace tzw;
namespace fs = std::filesystem;

int failures = 0;

void expect(bool valid, const std::string& context)
{
    if (!valid)
    {
        std::cerr << "Failed: " << context << '\n';
        ++failures;
    }
}

void checkMember(DeviceShaderBindingInfo& block, const std::string& name, size_t offset, size_t size)
{
    const int i = block.getBlockMemberIndex(name);
    expect(i >= 0 && block.m_member[i].offset == offset && block.m_member[i].size == size,
        block.name + "." + name);
}

void checkSharedSource()
{
    const std::string source = R"(
        float4 Transform(float4 position : ATTRIBUTE0) : SV_Position { return position; }
        float4 Shade() : SV_Target0 { return 1; }
        float4 ShadeAlternate() : SV_Target0 { return 0; }
    )";
    for (const char* name : {"Transform", "Shade", "ShadeAlternate"})
    {
        const ShaderSource stage{"shared.hlsl", name};
        const auto type = stage.entry == "Transform" ? DeviceShaderType::VertexShader : DeviceShaderType::FragmentShader;
        DeviceShaderVK shader;
        std::vector<uint32_t> code;
        if (!shader.compileAndReflect(source.data(), source.size(), type, stage, code))
        {
            expect(false, stage.entry);
            continue;
        }
        const auto entries = spirv_cross::Compiler(code).get_entry_points_and_stages();
        expect(entries.size() == 1 && entries.front().name == stage.entry && shader.getEntryPoint() == stage.entry,
            "custom entry " + stage.entry);
    }
}

struct Stage
{
    DeviceShaderType type;
    const char* entry;
};

void checkShader(const fs::path& path, const std::string& source, Stage stage, bool instanced, ShaderDebugOptions debug)
{
    const std::string file = path.filename().string();
    const auto type = stage.type;
    const std::string entryName = stage.entry;
    DeviceShaderVK shader;
    std::vector<uint32_t> code;
    ShaderDefines defines;
    if (instanced) defines.emplace_back("FLAG_EnableInstanced=1");
    if (!shader.compileAndReflect(source.data(), source.size(), type, {"HLSL/" + file, entryName}, code, defines, debug))
    {
        expect(false, file + "::" + entryName);
        return;
    }
    expect(!code.empty() && code.front() == 0x07230203, file);
    const std::string binary(reinterpret_cast<const char*>(code.data()), code.size() * sizeof(uint32_t));
    expect((binary.find("NonSemantic.Shader.DebugInfo.100") != std::string::npos) == debug.enabled,
        file + " debug metadata");
    expect((binary.find(source) != std::string::npos) == debug.enabled, file + " exact embedded source");
    if (debug.enabled)
    {
        expect(binary.find("HLSL/" + file) != std::string::npos, file + " source filename");
        expect(!shader.getDebugName().empty(), file + " object name");
    }
    // Read back the final module, including sparse vertex slots and independently
    // compiled pixel inputs. DXC can remove unused inputs from either stage.
    spirv_cross::Compiler module(code);
    const auto entries = module.get_entry_points_and_stages();
    expect(entries.size() == 1 && entries.front().name == entryName && shader.getEntryPoint() == entryName,
        file + " entry point");
    const spirv_cross::ShaderResources resources = module.get_shader_resources();
    if (file == "GeometryPass_v.hlsl" && instanced)
    {
        std::set<unsigned> locations;
        for (const auto& input : resources.stage_inputs)
            locations.insert(module.get_decoration(input.id, spv::DecorationLocation));
        for (unsigned i = 8; i <= 12; ++i)
            expect(locations.count(i) == 1, "Instancing slot " + std::to_string(i));
    }
    if (file == "VoxelTerrain.hlsl" && type == DeviceShaderType::FragmentShader)
    {
        bool worldPosition = false;
        for (const auto& input : resources.stage_inputs)
            if (module.get_decoration(input.id, spv::DecorationLocation) == 22) worldPosition = true;
        expect(worldPosition, "Terrain world position slot");
    }
    if (file == "BrightPass.hlsl" || file == "DownSample.hlsl" || file == "BlurH.hlsl" || file == "BlurV.hlsl")
    {
        expect(resources.storage_images.size() == 2, file + " storage images");
        for (const auto& image : resources.storage_images)
            expect(module.get_type(image.type_id).image.format == spv::ImageFormatRgba16f, file + " RGBA16F");
    }
    auto& names = shader.getNameInfoMap();
    if (file == "IMGUI.hlsl")
    {
        const bool vertex = type == DeviceShaderType::VertexShader;
        expect(names.count("t_ObjectUniform") == vertex && names.count("t_shaderUnifom") == vertex &&
            names.count("SpriteTexture") == !vertex && names.count("SpriteTextureSampler") == !vertex,
            file + " stage-specific resources for " + entryName);
    }
    if (file == "PointLight.hlsl")
    {
        expect(names.count("t_ObjectUniform") && !names.count("RT_position"), file + " unused G-buffer input");
        expect(names.count("RT_depth") == (type == DeviceShaderType::FragmentShader),
            file + " depth texture only in PSMain");
    }
    if (file == "HBAO_f.hlsl")
        expect(!shader.getSetInfoMap().count(1) && names.count("RT_depth"), file + " no per-object set");
    if (file == "TSAA_f.hlsl")
        expect(names.count("RT_depth") && !names.count("RT_depthSampler") && names.count("RT_CurrSceneSampler"),
            file + " Load needs no sampler");
    const auto materialBlock = names.find("t_shaderUnifom");
    if (materialBlock != names.end())
        expect(materialBlock->second.binding == 0 && materialBlock->second.set == 0, file + " material block");
    for (const auto& entry : shader.getSetInfoMap())
    {
        std::set<int> bindings;
        for (const DeviceShaderBindingInfo& info : entry.second)
        {
            expect(bindings.insert(info.binding).second, file + " duplicate binding " + info.name);
            if (info.type == DeviceShaderBindingType::Sampler)
            {
                const auto image = std::find_if(entry.second.begin(), entry.second.end(),
                    [&info](const DeviceShaderBindingInfo& candidate)
                    {
                        return candidate.type == DeviceShaderBindingType::SampledImage &&
                            candidate.binding + static_cast<int>(DeviceShaderVK::SamplerBindingOffset) == info.binding;
                    });
                expect(image != entry.second.end() && image->arraySize == info.arraySize,
                    file + " texture for " + info.name);
            }
        }
    }
    if (file == "GeometryPass_v.hlsl")
    {
        DeviceShaderBindingInfo& object = names["t_ObjectUniform"];
        expect(object.set == 1 && object.binding == 0 && object.size == sizeof(ItemUniform), file + " ItemUniform");
        checkMember(object, "mvp", offsetof(ItemUniform, wvp), sizeof(Matrix44));
        checkMember(object, "wv", offsetof(ItemUniform, wv), sizeof(Matrix44));
        checkMember(object, "TU_mMatrix", offsetof(ItemUniform, world), sizeof(Matrix44));
        checkMember(object, "view", offsetof(ItemUniform, view), sizeof(Matrix44));
        checkMember(object, "projection", offsetof(ItemUniform, projection), sizeof(Matrix44));
        checkMember(object, "outlineColor", offsetof(ItemUniform, outlineColor), sizeof(vec4));
        checkMember(object, "tint", offsetof(ItemUniform, tint), sizeof(vec4));
        checkMember(names["t_shaderUnifom"], "TU_color", 0, sizeof(vec4));
    }
    if (file == "GlobalFog_f.hlsl")
    {
        auto& material = names["t_shaderUnifom"];
        checkMember(material, "TU_camPos", 32, sizeof(vec3));
        checkMember(material, "TU_fogView", 48, sizeof(vec4));
        checkMember(material, "TU_viewProjectInverted", 64, sizeof(Matrix44));
        expect(names.count("RT_depth") && names["RT_depth"].binding == 5, "fog reads G-buffer depth");
    }
    if (file == "LightPassDir_f.hlsl")
    {
        DeviceShaderBindingInfo& material = names["t_shaderUnifom"];
        checkMember(material, "TU_camPos", 16, sizeof(vec3));
        checkMember(material, "TU_viewProjectInverted", 32, sizeof(Matrix44));
        checkMember(material, "TU_LightVP", 144, 3 * sizeof(Matrix44));
        checkMember(material, "TU_ShadowCascadeCount", 336, sizeof(int));
        expect(names["TU_ShadowMap"].binding == 8 && names["TU_ShadowMap"].arraySize == 3, "CSM array");
    }
    if (file == "HiZ.hlsl")
    {
        expect(names["reduction"].binding == 0 && names["pyramid"].binding == 2 &&
            names.count("depth") == (entryName == "BuildTiles"), entryName + " Hi-Z bindings");
        expect(resources.storage_images.size() == 1 &&
            module.get_type(resources.storage_images.front().type_id).image.format == spv::ImageFormatR32ui,
            entryName + " R32_UINT depth pyramid");
    }
    if (file == "SSR_f.hlsl" || file == "SSGI_f.hlsl")
        expect(names["RT_HiZ"].binding == (file == "SSR_f.hlsl" ? 10 : 5), file + " Hi-Z binding");
    if (file == "SDFGI.hlsl")
    {
        const std::map<std::string, std::set<int>> expected = {
            {"ClearKeys", {0,7}}, {"Inject", {0,1,7}}, {"Resolve", {0,1,2,3,4,6,7}},
            {"DistanceX", {0,6,8}}, {"DistanceY", {0,7,8}}, {"DistanceZ", {0,6,7,8}},
            {"ClearHistory", {0,9}}, {"Trace", {0,1,3,5,6,8,9,10,12,13,12 + DeviceShaderVK::SamplerBindingOffset}},
            {"Composite", {0,1,2,3,4,10,11,12,13,12 + DeviceShaderVK::SamplerBindingOffset}}, {"Visualize", {0,5,6,8,11}}};
        std::set<int> slots;
        for (auto& pair : names) slots.insert(pair.second.binding);
        expect(slots == expected.at(entryName), entryName + " SDFGI bindings");
        if (names.count("frame"))
        {
            checkMember(names["frame"], "origin", 384, 16);
            checkMember(names["frame"], "lightColor", 640, 128);
            checkMember(names["frame"], "ibl", 768, 16);
            checkMember(names["frame"], "sampling", 800, 16);
        }
        for (const auto& image : resources.storage_images)
        {
            const auto& info = module.get_type(image.type_id).image;
            const bool volume = module.get_decoration(image.id, spv::DecorationBinding) < 9;
            expect(info.dim == (volume ? spv::Dim3D : spv::Dim2D) &&
                info.format == (volume ? spv::ImageFormatR32ui : spv::ImageFormatRgba16f),
                entryName + " storage texture dimension and format");
        }
    }
    if (file == "BrightPass.hlsl")
    {
        checkMember(names["t_shaderUnifom"], "TU_OutSize", 8, sizeof(vec2));
        expect(names["inBuffer"].type == DeviceShaderBindingType::StorageImage &&
            names["targetBuffer"].type == DeviceShaderBindingType::StorageImage, "Bloom images");
    }
}
}

int runHlslMatrixProbe(const std::filesystem::path& directory);

int main(int argc, char** argv)
{
    if (argc == 3 && std::string(argv[2]) == "--gpu") return runHlslMatrixProbe(argv[1]);
    if (argc != 2) return 1;
    const fs::path directory(argv[1]);
    expect(fs::exists(directory / "GeometryPass_v.hlsl") && fs::exists(directory / "LightPassDir_f.hlsl") &&
        fs::exists(directory / "BrightPass.hlsl") && fs::exists(directory / "IMGUI.hlsl") &&
        fs::exists(directory / "vulkanTest.hlsl"), "Required shaders");
    checkSharedSource();
    int count = 0;
    for (const auto& entry : fs::directory_iterator(directory))
    {
        if (entry.path().extension() != ".hlsl") continue;
        std::ifstream file(entry.path(), std::ios::binary);
        const std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        std::vector<Stage> stages = {
            {DeviceShaderType::VertexShader, "VSMain"},
            {DeviceShaderType::FragmentShader, "PSMain"},
            {DeviceShaderType::ComputeShader, "CSMain"}
        };
        if (entry.path().filename() == "HiZ.hlsl")
            stages = {{DeviceShaderType::ComputeShader, "BuildTiles"}, {DeviceShaderType::ComputeShader, "Reduce"}};
        if (entry.path().filename() == "SDFGI.hlsl")
        {
            stages.clear();
            for (const char* name : {"ClearKeys", "Inject", "Resolve", "DistanceX", "DistanceY",
                                    "DistanceZ", "ClearHistory", "Trace", "Composite", "Visualize"})
                stages.push_back({DeviceShaderType::ComputeShader, name});
        }
        const int before = count;
        for (const Stage& stage : stages)
        {
            if (source.find(stage.entry) == std::string::npos) continue;
            for (const auto debug : {ShaderDebugOptions{}, ShaderDebugOptions{true, false},
                                     ShaderDebugOptions{true, true}})
            {
                checkShader(entry.path(), source, stage, false, debug);
                ++count;
                if (source.find("FLAG_EnableInstanced") != std::string::npos)
                {
                    checkShader(entry.path(), source, stage, true, debug);
                    ++count;
                }
            }
        }
        expect(count > before, entry.path().string() + " has a shader entry");
    }
    std::cout << "Compiled and reflected " << count << " HLSL variants, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
