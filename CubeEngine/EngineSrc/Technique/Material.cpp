#include "Material.h"
#include "../Shader/ShaderMgr.h"
#include "Engine/Engine.h"
#include "Texture/TextureMgr.h"
#include "Utility/file/Tfile.h"
#include "Utility/log/Log.h"
#include <cstring>
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <mutex>
#include <memory>
#include <stdexcept>
#include <unordered_map>

namespace tzw
{
namespace
{

RenderFlag::BlendingFactor parseBlendFactor(const std::string& str, RenderFlag::BlendingFactor defaultFactor)
{
    if(str == "One")
    {
        return RenderFlag::BlendingFactor::One;
    }
    if(str == "Zero")
    {
        return RenderFlag::BlendingFactor::Zero;
    }
    if(str == "SrcAlpha")
    {
        return RenderFlag::BlendingFactor::SrcAlpha;
    }
    if(str == "OneMinusSrcAlpha")
    {
        return RenderFlag::BlendingFactor::OneMinusSrcAlpha;
    }
    if(str == "ConstantAlpha")
    {
        return RenderFlag::BlendingFactor::ConstantAlpha;
    }
    return defaultFactor;
}

RenderFlag::CullMode parseCullMode(const std::string& str, RenderFlag::CullMode defaultMode)
{
    if(str == "front" || str == "Front")
    {
        return RenderFlag::CullMode::Front;
    }
    if(str == "back" || str == "Back")
    {
        return RenderFlag::CullMode::Back;
    }
    return defaultMode;
}

RasterFillMode parseRasterFillMode(const std::string& str, RasterFillMode defaultMode)
{
    if(str == "Wireframe")
    {
        return RasterFillMode::Wireframe;
    }
    if(str == "Fill")
    {
        return RasterFillMode::Fill;
    }
    return defaultMode;
}

void applyRenderState(MaterialTechnique& technique, rapidjson::Value& doc)
{
    if(doc.HasMember("cullFace"))
    {
        technique.m_isCullFace = doc["cullFace"].GetBool();
    }
    if(doc.HasMember("CullMode"))
    {
        technique.m_cullMode = parseCullMode(doc["CullMode"].GetString(), technique.m_cullMode);
    }
    if(doc.HasMember("RasterFillMode"))
    {
        technique.m_rasterFillMode = parseRasterFillMode(doc["RasterFillMode"].GetString(), technique.m_rasterFillMode);
    }
    if(doc.HasMember("DepthTestEnable"))
    {
        technique.m_isDepthTestEnable = doc["DepthTestEnable"].GetBool();
    }
    if(doc.HasMember("DepthWriteEnable"))
    {
        technique.m_isDepthWriteEnable = doc["DepthWriteEnable"].GetBool();
    }
    if(doc.HasMember("BlendEnable"))
    {
        technique.m_isEnableBlend = doc["BlendEnable"].GetBool();
    }
    if(doc.HasMember("EnableInstanced"))
    {
        technique.m_isEnableInstanced = doc["EnableInstanced"].GetBool();
    }
    if(doc.HasMember("SrcBlendFactor"))
    {
        technique.m_factorSrc = parseBlendFactor(doc["SrcBlendFactor"].GetString(), technique.m_factorSrc);
    }
    if(doc.HasMember("DstBlendFactor"))
    {
        technique.m_factorDst = parseBlendFactor(doc["DstBlendFactor"].GetString(), technique.m_factorDst);
    }
}

void loadAttribute(ShadingParams& params, rapidjson::Value& attribute)
{
    if(!attribute.IsObject() || !attribute.HasMember("name") || !attribute["name"].IsString() ||
        !attribute.HasMember("type") || !attribute["type"].IsString())
        throw std::runtime_error("Expected a named and typed material attribute");
    auto theName = attribute["name"].GetString();
    const auto value = attribute.FindMember("value");
    const auto defaultValue = attribute.FindMember("default");
    const rapidjson::Value empty;
    const auto& val = value != attribute.MemberEnd() ? value->value :
        (defaultValue != attribute.MemberEnd() ? defaultValue->value : empty);
    const bool hasDefaultVal = !val.IsNull() && (!val.IsArray() || !val.Empty());

    std::string typeStr = attribute["type"].GetString();
    const auto* inherited = params.findVar(theName);
    TechniqueVar var = inherited ? *inherited : TechniqueVar();
    if(typeStr == "int")
    {
        if(hasDefaultVal)
        {
            var.setI(val.GetInt());
        }
        if(attribute.HasMember("ui_info"))
        {
            auto& uiInfo = attribute["ui_info"];
            if(uiInfo.HasMember("range"))
            {
                var.data.i_min = uiInfo["range"][0].GetInt();
                var.data.i_max = uiInfo["range"][1].GetInt();
            }
        }
    }
    else if(typeStr == "float")
    {
        if(hasDefaultVal)
        {
            var.setF(val.GetDouble());
        }
        if(attribute.HasMember("ui_info"))
        {
            auto& uiInfo = attribute["ui_info"];
            if(uiInfo.HasMember("range"))
            {
                var.data.f_min = uiInfo["range"][0].GetDouble();
                var.data.f_max = uiInfo["range"][1].GetDouble();
            }
        }
    }
    else if(typeStr == "vec2")
    {
        if(hasDefaultVal)
        {
            var.setV2(vec2(val[0].GetDouble(), val[1].GetDouble()));
        }
    }
    else if(typeStr == "vec3")
    {
        if(hasDefaultVal)
        {
            var.setV3(vec3(val[0].GetDouble(), val[1].GetDouble(), val[2].GetDouble()));
        }
    }
    else if(typeStr == "vec4")
    {
        if(hasDefaultVal)
        {
            var.setV4(vec4(val[0].GetDouble(), val[1].GetDouble(), val[2].GetDouble(), val[3].GetDouble()));
        }
    }
    else if(typeStr.find("semantic_") == 0)
    {
        if(typeStr == "semantic_WinSize")
        {
            var.setAsSemantic(TechniqueVar::SemanticType::WIN_SIZE);
        }
        else if(typeStr == "semantic_Model")
        {
            var.setAsSemantic(TechniqueVar::SemanticType::Model);
        }
        else if(typeStr == "semantic_ViewProjectInverted")
        {
            var.setAsSemantic(TechniqueVar::SemanticType::InvertedViewProj);
        }
        else if(typeStr == "semantic_CameraPos")
        {
            var.setAsSemantic(TechniqueVar::SemanticType::CamPos);
        }
        else if(typeStr == "semantic_CameraDir")
        {
            var.setAsSemantic(TechniqueVar::SemanticType::CamDir);
        }
        else if(typeStr == "semantic_SunDirection")
        {
            var.setAsSemantic(TechniqueVar::SemanticType::SunDirection);
        }
        else if(typeStr == "semantic_SunColor")
        {
            var.setAsSemantic(TechniqueVar::SemanticType::SunColor);
        }
        else if(typeStr == "semantic_CamInfo")
        {
            var.setAsSemantic(TechniqueVar::SemanticType::CamInfo);
        }
    }
    params.setVar(theName, var);
}

std::string resolvePathInFolder(const std::string& filePath, const std::string& envFolder)
{
    const auto local = (std::filesystem::path(envFolder) / filePath).lexically_normal().generic_string();
    if(envFolder.empty() || filePath.compare(0, 2, "./") == 0 || filePath.compare(0, 3, "../") == 0 || Tfile::shared()->isExist(local))
    {
        return local;
    }
    return filePath;
}

void loadTextureMapSlot(std::unordered_map<std::string, unsigned int>& texSlotMap, rapidjson::Value& tex)
{
    std::string name = tex[0].GetString();
    texSlotMap[name] = tex[1].GetInt();
}

void loadDefaultTextureMapParam(ShadingParams& params, rapidjson::Value& tex, std::string envFolder)
{
    std::string name = tex[0].GetString();
    if(tex.Size() > 2 && strlen(tex[2].GetString()))
    {
        auto texturePath = resolvePathInFolder(tex[2].GetString(), envFolder);
        Texture * texture = TextureMgr::shared()->getByPath(texturePath, true);
        params.setTex(name, texture);
    }
    else
    {
        if(name == "DiffuseMap")
        {
            params.setTex(name, TextureMgr::shared()->getByPath("Texture/BuiltInTexture/defaultMetallic.DDS", true));
        }
        else if(name == "MetallicMap")
        {
            params.setTex(name, TextureMgr::shared()->getByPath("Texture/BuiltInTexture/defaultMetallic.DDS", true));
        }
        else if(name == "RoughnessMap")
        {
            params.setTex(name, TextureMgr::shared()->getByPath("Texture/BuiltInTexture/defaultRoughnessMap.DDS", true));
        }
        else if(name == "NormalMap")
        {
            params.setTex(name, TextureMgr::shared()->getByPath("Texture/BuiltInTexture/defaultNormalMap.DDS", true));
        }
        else
        {
            params.setTex(name, nullptr);
        }
    }
}

void loadDefaultTextureMap(ShadingParams& params, std::unordered_map<std::string, unsigned int>& texSlotMap, rapidjson::Value& tex, std::string envFolder)
{
    loadTextureMapSlot(texSlotMap, tex);
    loadDefaultTextureMapParam(params, tex, envFolder);
}


}

const std::shared_ptr<MaterialRenderProxy>& MaterialBinding::syncRenderProxy()
{
    if (!m_renderProxy) m_renderProxy = std::make_shared<MaterialRenderProxy>();
    m_renderProxy->sync(getMaterial(), *getShadingParams());
    return m_renderProxy;
}

void MaterialRenderProxy::sync(Material* material, const ShadingParams& params)
{
    const auto revision = params.revision();
    if (m_material == material && m_revision == revision) return;
    m_material = material;
    m_owner = material->weak_from_this().lock();
    m_shadingParams.copyResolved(params);
    m_revision = revision;
}

Material::Material()
    : m_drawPassType(DrawPassType::GBuffer)
{
    m_techniques[MaterialTechniqueType::Default] = MaterialTechnique();
}

Material * Material::clone() const
{
    auto material = new Material();
    material->m_sourcePath = m_sourcePath;
    material->m_name = m_name;
    material->m_shadingParams.copyFrom(m_shadingParams);
    material->m_texSlotMap = m_texSlotMap;
    material->m_techniques = m_techniques;
    material->m_drawPassType = m_drawPassType;
    return material;
}

void Material::loadFromFile(std::string filePath)
{
    rapidjson::Document doc;
    auto data = Tfile::shared()->getData(filePath, true);
    doc.Parse<rapidjson::kParseDefaultFlags>(data.getString().c_str());
    if(doc.HasParseError())
    {
        throw std::runtime_error("Invalid material JSON in " + filePath + " at offset " + std::to_string(doc.GetErrorOffset()));
    }

    m_sourcePath = filePath;
    loadFromJson(doc, Tfile::shared()->getFolder(filePath));
}

void Material::loadFromJson(rapidjson::Value& doc, std::string envFolder)
{
    if(!doc.IsObject())
        throw std::runtime_error("Invalid material definition in " + m_sourcePath);
    if(doc.HasMember("base"))
    {
        if(!doc["base"].IsString() || !doc["base"].GetStringLength())
            throw std::runtime_error("Expected a base material path in " + m_sourcePath);
        const auto path = m_sourcePath;
        *this = *getFromFile(doc["base"].GetString(), envFolder);
        m_sourcePath = path;
        applyDefinitionOverrides(doc, envFolder);
        return;
    }
    m_shadingParams = ShadingParams();
    m_texSlotMap.clear();
    m_techniques.clear();
    m_techniques[MaterialTechniqueType::Default] = MaterialTechnique();
    m_drawPassType = DrawPassType::GBuffer;

    if(doc.HasMember("name"))
    {
        m_name = doc["name"].GetString();
    }

    if(doc.HasMember("DrawPassType"))
    {
        m_drawPassType = parseDrawPassType(doc["DrawPassType"].GetString(), m_drawPassType);
    }

    if(!doc.HasMember("techniques") || !doc["techniques"].IsObject() || !doc["techniques"].HasMember("default"))
    {
        tlog("[error] material missing techniques.default. file=%s material=%s", m_sourcePath.c_str(), m_name.c_str());
        abort();
    }

    MaterialTechnique defaultRenderState;
    applyRenderState(defaultRenderState, doc);

    auto& techniques = doc["techniques"];
    for(auto iter = techniques.MemberBegin(); iter != techniques.MemberEnd(); ++iter)
    {
        if(!iter->value.IsObject())
        {
            tlog("[error] material technique must be an object. file=%s material=%s technique=%s", m_sourcePath.c_str(), m_name.c_str(), iter->name.GetString());
            abort();
        }
        auto type = materialTechniqueTypeFromString(iter->name.GetString());
        auto& technique = m_techniques[type];
        loadTechnique(technique, iter->value, envFolder, defaultRenderState);
    }

    if(!doc.HasMember("property"))
    {
        updateFullDescriptionStr();
        return;
    }

    auto& materialInfo = doc["property"];
    if(materialInfo.HasMember("attributes"))
    {
        auto& attributes = materialInfo["attributes"];
        for(unsigned int i = 0; i < attributes.Size(); i++)
        {
            loadAttribute(m_shadingParams, attributes[i]);
        }
    }

    if(materialInfo.HasMember("maps"))
    {
        auto& texMap = materialInfo["maps"];
        for(unsigned int i = 0; i < texMap.Size(); i++)
        {
            loadDefaultTextureMap(m_shadingParams, m_texSlotMap, texMap[i], envFolder);
        }
    }

    updateFullDescriptionStr();
}

void Material::applyDefinitionOverrides(rapidjson::Value& doc, const std::string& folder)
{
    if(doc.HasMember("name"))
        m_name = doc["name"].GetString();
    if(doc.HasMember("DrawPassType"))
        m_drawPassType = parseDrawPassType(doc["DrawPassType"].GetString(), m_drawPassType);
    for(auto& entry : m_techniques)
        applyRenderState(entry.second, doc);
    if(doc.HasMember("techniques"))
    {
        auto& techniques = doc["techniques"];
        if(!techniques.IsObject())
            throw std::runtime_error("Expected named material techniques in " + m_sourcePath);
        for(auto it = techniques.MemberBegin(); it != techniques.MemberEnd(); ++it)
        {
            if(!it->value.IsObject())
                throw std::runtime_error("Expected a material technique object in " + m_sourcePath);
            auto& technique = getTechnique(materialTechniqueTypeFromString(it->name.GetString()));
            if(it->value.HasMember("shaders"))
            {
                const auto inherited = technique;
                loadTechnique(technique, it->value, folder, inherited);
            }
            else
                applyRenderState(technique, it->value);
        }
    }
    if(doc.HasMember("attributes"))
    {
        if(!doc["attributes"].IsArray())
            throw std::runtime_error("Expected material attributes array in " + m_sourcePath);
        for(auto& attribute : doc["attributes"].GetArray())
            loadAttribute(m_shadingParams, attribute);
    }
    if(doc.HasMember("maps"))
    {
        auto& maps = doc["maps"];
        if(!maps.IsObject())
            throw std::runtime_error("Expected named texture maps in " + m_sourcePath);
        for(auto it = maps.MemberBegin(); it != maps.MemberEnd(); ++it)
        {
            if(!it->value.IsString() || !it->value.GetStringLength())
                throw std::runtime_error("Invalid texture path in " + m_sourcePath);
            auto texturePath = resolvePathInFolder(it->value.GetString(), folder);
            setDefaultTex(it->name.GetString(), TextureMgr::shared()->getByPath(texturePath, true));
        }
    }
    reload();
}

std::string Material::assetKey(const std::string& path)
{
    auto key = std::filesystem::path(path).lexically_normal().generic_string();
#ifdef _WIN32
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
    return key;
}

Material * Material::getFromLib(std::string name)
{
    return getFromFile("MatLibs/" + name + ".matdef");
}

Material * Material::getFromFile(std::string filePath, const std::string& folder)
{
    static std::recursive_mutex mutex;
    static std::unordered_map<std::string, std::unique_ptr<Material>> cache;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    filePath = resolvePathInFolder(filePath, folder);
    if(std::filesystem::path(filePath).extension() != ".matdef")
        throw std::runtime_error("Expected a .matdef file: " + filePath);
    const auto key = assetKey(filePath);
    auto [it, inserted] = cache.try_emplace(key);
    if(!inserted)
    {
        if(!it->second)
            throw std::runtime_error("Circular material definition: " + filePath);
        return it->second.get();
    }
    try
    {
        if(!Tfile::shared()->isExist(filePath))
            throw std::runtime_error("Material definition not found: " + filePath);
        auto material = std::make_unique<Material>();
        material->loadFromFile(filePath);
        auto& loaded = cache.at(key);
        loaded = std::move(material);
        return loaded.get();
    }
    catch(...)
    {
        cache.erase(key);
        throw;
    }
}

ShaderProgram * Material::getProgram() const
{
    return getDefaultTechnique().m_program;
}

unsigned int Material::getMapSlot(std::string mapName)
{
    return m_texSlotMap[mapName];
}

bool Material::getIsCullFace() const
{
    return getDefaultTechnique().m_isCullFace;
}

void Material::setIsCullFace(bool newVal)
{
    bool needReload = false;
    for(auto& item : m_techniques)
    {
        auto& technique = item.second;
        if(technique.m_isCullFace != newVal)
        {
            technique.m_isCullFace = newVal;
            needReload = true;
        }
    }
    if(needReload)
    {
        reload();
    }
}

void Material::setIsCullFace(MaterialTechniqueType type, bool newVal)
{
    auto& technique = getTechnique(type);
    if(technique.m_isCullFace == newVal)
    {
        return;
    }
    technique.m_isCullFace = newVal;
    reload();
}

RenderFlag::CullMode Material::getCullMode() const
{
    return getDefaultTechnique().m_cullMode;
}

void Material::setCullMode(RenderFlag::CullMode newCullMode)
{
    for(auto& item : m_techniques)
    {
        item.second.m_cullMode = newCullMode;
    }
    updateFullDescriptionStr();
}

void Material::setCullMode(MaterialTechniqueType type, RenderFlag::CullMode newCullMode)
{
    getTechnique(type).m_cullMode = newCullMode;
    updateFullDescriptionStr();
}

bool Material::isIsDepthTestEnable() const
{
    return getDefaultTechnique().m_isDepthTestEnable;
}

void Material::setIsDepthTestEnable(bool isDepthTestEnable)
{
    for(auto& item : m_techniques)
    {
        item.second.m_isDepthTestEnable = isDepthTestEnable;
    }
    updateFullDescriptionStr();
}

void Material::setIsDepthTestEnable(MaterialTechniqueType type, bool isDepthTestEnable)
{
    getTechnique(type).m_isDepthTestEnable = isDepthTestEnable;
    updateFullDescriptionStr();
}

bool Material::isIsDepthWriteEnable() const
{
    return getDefaultTechnique().m_isDepthWriteEnable;
}

void Material::setIsDepthWriteEnable(bool isDepthWriteEnable)
{
    for(auto& item : m_techniques)
    {
        item.second.m_isDepthWriteEnable = isDepthWriteEnable;
    }
    updateFullDescriptionStr();
}

void Material::setIsDepthWriteEnable(MaterialTechniqueType type, bool isDepthWriteEnable)
{
    getTechnique(type).m_isDepthWriteEnable = isDepthWriteEnable;
    updateFullDescriptionStr();
}

bool Material::isEnableInstanced() const
{
    return getDefaultTechnique().m_isEnableInstanced;
}

void Material::setIsEnableInstanced(bool isEnableInstanced)
{
    bool needReload = false;
    for(auto& item : m_techniques)
    {
        auto& technique = item.second;
        if(technique.m_isEnableInstanced != isEnableInstanced)
        {
            technique.m_isEnableInstanced = isEnableInstanced;
            needReload = true;
        }
    }
    if(needReload)
    {
        reload();
    }
}

void Material::setIsEnableInstanced(MaterialTechniqueType type, bool isEnableInstanced)
{
    auto& technique = getTechnique(type);
    if(technique.m_isEnableInstanced == isEnableInstanced)
    {
        return;
    }
    technique.m_isEnableInstanced = isEnableInstanced;
    reload();
}

RenderFlag::BlendingFactor Material::getFactorSrc() const
{
    return getDefaultTechnique().m_factorSrc;
}

void Material::setFactorSrc(RenderFlag::BlendingFactor factorSrc)
{
    for(auto& item : m_techniques)
    {
        item.second.m_factorSrc = factorSrc;
    }
    updateFullDescriptionStr();
}

void Material::setFactorSrc(MaterialTechniqueType type, RenderFlag::BlendingFactor factorSrc)
{
    getTechnique(type).m_factorSrc = factorSrc;
    updateFullDescriptionStr();
}

RenderFlag::BlendingFactor Material::getFactorDst() const
{
    return getDefaultTechnique().m_factorDst;
}

void Material::setFactorDst(RenderFlag::BlendingFactor factorDst)
{
    for(auto& item : m_techniques)
    {
        item.second.m_factorDst = factorDst;
    }
    updateFullDescriptionStr();
}

void Material::setFactorDst(MaterialTechniqueType type, RenderFlag::BlendingFactor factorDst)
{
    getTechnique(type).m_factorDst = factorDst;
    updateFullDescriptionStr();
}

bool Material::isIsEnableBlend() const
{
    return getDefaultTechnique().m_isEnableBlend;
}

void Material::setIsEnableBlend(bool isEnableBlend)
{
    for(auto& item : m_techniques)
    {
        item.second.m_isEnableBlend = isEnableBlend;
    }
    updateFullDescriptionStr();
}

void Material::setIsEnableBlend(MaterialTechniqueType type, bool isEnableBlend)
{
    getTechnique(type).m_isEnableBlend = isEnableBlend;
    updateFullDescriptionStr();
}

PrimitiveTopology Material::getPrimitiveTopology() const
{
    return getDefaultTechnique().m_primitiveTopology;
}

void Material::setPrimitiveTopology(PrimitiveTopology newTopology)
{
    for(auto& item : m_techniques)
    {
        item.second.m_primitiveTopology = newTopology;
    }
    updateFullDescriptionStr();
}

void Material::setPrimitiveTopology(MaterialTechniqueType type, PrimitiveTopology newTopology)
{
    getTechnique(type).m_primitiveTopology = newTopology;
    updateFullDescriptionStr();
}

RasterFillMode Material::getRasterFillMode() const
{
    return getDefaultTechnique().m_rasterFillMode;
}

void Material::setRasterFillMode(RasterFillMode newMode)
{
    for(auto& item : m_techniques)
    {
        item.second.m_rasterFillMode = newMode;
    }
    updateFullDescriptionStr();
}

void Material::setRasterFillMode(MaterialTechniqueType type, RasterFillMode newMode)
{
    getTechnique(type).m_rasterFillMode = newMode;
    updateFullDescriptionStr();
}

DrawPassType Material::getDrawPassType() const
{
    return m_drawPassType;
}

void Material::setDrawPassType(DrawPassType drawPassType)
{
    m_drawPassType = drawPassType;
    updateFullDescriptionStr();
}

void Material::setDefaultVar(std::string name, const float& value)
{
    m_shadingParams.setVar(name, value);
}

void Material::setDefaultVar(std::string name, const int& value)
{
    m_shadingParams.setVar(name, value);
}

void Material::setDefaultVar(std::string name, const vec2& value)
{
    m_shadingParams.setVar(name, value);
}

void Material::setDefaultVar(std::string name, const vec3& value)
{
    m_shadingParams.setVar(name, value);
}

void Material::setDefaultVar(std::string name, const vec4& value)
{
    m_shadingParams.setVar(name, value);
}

void Material::setDefaultTex(std::string name, Texture* texture)
{
    m_shadingParams.setTex(name, texture);
}

uint32_t Material::getMutationFlag() const
{
    return getDefaultTechnique().getMutationFlag();
}

uint32_t Material::getMaterialFlag() const
{
    return getDefaultTechnique().getMaterialFlag();
}

const std::string& Material::getFullDescriptionStr() const
{
    return getDefaultTechnique().getFullDescriptionStr();
}

void Material::reload()
{
    for(auto& item : m_techniques)
    {
        auto& technique = item.second;
        if(!technique.m_vs.path.empty() && !technique.m_fs.path.empty())
        {
            technique.m_program = ShaderMgr::shared()->getByPath(technique.getMutationFlag(), technique.m_vs, technique.m_fs);
            if(!technique.m_program)
            {
                tlog("[error] bad program!!! file=%s material=%s technique=%s", m_sourcePath.c_str(), m_name.c_str(), materialTechniqueTypeToString(item.first));
                abort();
            }
        }
    }
    updateFullDescriptionStr();
}

MaterialTechnique& Material::getTechnique(MaterialTechniqueType type)
{
    auto iter = m_techniques.find(type);
    if(iter == m_techniques.end())
    {
        tlog("[error] material missing technique. file=%s material=%s technique=%s", m_sourcePath.c_str(), m_name.c_str(), materialTechniqueTypeToString(type));
        abort();
    }
    return iter->second;
}

const MaterialTechnique& Material::getTechnique(MaterialTechniqueType type) const
{
    auto iter = m_techniques.find(type);
    if(iter == m_techniques.end())
    {
        tlog("[error] material missing technique. file=%s material=%s technique=%s", m_sourcePath.c_str(), m_name.c_str(), materialTechniqueTypeToString(type));
        abort();
    }
    return iter->second;
}

std::vector<MaterialTechniqueType> Material::getTechniqueTypes() const
{
    std::vector<MaterialTechniqueType> result;
    result.reserve(m_techniques.size());
    for(auto& item : m_techniques)
    {
        result.emplace_back(item.first);
    }
    return result;
}

MaterialTechnique& Material::getDefaultTechnique()
{
    return getTechnique(MaterialTechniqueType::Default);
}

const MaterialTechnique& Material::getDefaultTechnique() const
{
    return getTechnique(MaterialTechniqueType::Default);
}

void Material::loadTechnique(MaterialTechnique& technique, rapidjson::Value& doc, std::string envFolder, const MaterialTechnique& defaultRenderState)
{
    (void)envFolder;
    technique = defaultRenderState;
    applyRenderState(technique, doc);

    if(!doc.HasMember("shaders") || !doc["shaders"].IsObject())
    {
        throw std::runtime_error("Expected shaders object in " + m_sourcePath);
    }

    const auto& shaders = doc["shaders"];
    const auto readStage = [&](const char* name, ShaderSource& stage)
    {
        if(!shaders.HasMember(name) && !stage.path.empty()) return;
        if(!shaders.HasMember(name) || !shaders[name].IsObject())
        {
            throw std::runtime_error(std::string("Expected shaders.") + name + " object in " + m_sourcePath);
        }
        const auto& value = shaders[name];
        const auto readField = [&](const char* key) -> std::string
        {
            if(!value.HasMember(key) || !value[key].IsString() || !value[key].GetStringLength())
            {
                throw std::runtime_error(std::string("Expected non-empty shaders.") + name + "." + key + " in " + m_sourcePath);
            }
            return value[key].GetString();
        };
        stage = {readField("path"), readField("entry")};
    };
    readStage("vs", technique.m_vs);
    readStage("fs", technique.m_fs);
    technique.m_program = ShaderMgr::shared()->getByPath(technique.getMutationFlag(), technique.m_vs, technique.m_fs);
    if(!technique.m_program)
    {
        tlog("[error] bad program!!! file=%s material=%s technique=default", m_sourcePath.c_str(), m_name.c_str());
        abort();
    }
    updateTechniqueFullDescriptionStr(technique);
}

void Material::updateTechniqueFullDescriptionStr(MaterialTechnique& technique)
{
    technique.updateFullDescriptionStr(m_drawPassType);
}

void Material::updateFullDescriptionStr()
{
    for(auto& item : m_techniques)
    {
        updateTechniqueFullDescriptionStr(item.second);
    }
}

} // namespace tzw
