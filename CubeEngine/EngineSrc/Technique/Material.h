#ifndef TZW_MATERIAL_H
#define TZW_MATERIAL_H

#include <memory>
#include <vector>
#include <string>
#include <unordered_map>
#include <cstdint>
#include "MaterialTechnique.h"
#include "ShadingParams.h"
#include "rapidjson/document.h"

namespace tzw
{

class Texture;

class Material;
class MaterialRenderProxy;

// Both shared materials and explicit instances can be bound to a draw.
class MaterialBinding
{
public:
    MaterialBinding() = default;
    // A copy has its own render identity, even for an inherited definition.
    MaterialBinding(const MaterialBinding&) {}
    MaterialBinding& operator=(const MaterialBinding&) { m_renderProxy.reset(); return *this; }
    virtual ~MaterialBinding() = default;
    const std::shared_ptr<MaterialRenderProxy>& syncRenderProxy();
    virtual Material* getMaterial() = 0;
    virtual ShadingParams* getShadingParams() = 0;

private:
    std::shared_ptr<MaterialRenderProxy> m_renderProxy;
};

// Shader programs and textures are shared. The render thread owns a resolved
// parameter set with no parent pointer into the next logic tick.
class MaterialRenderProxy : public MaterialBinding
{
public:
    Material* getMaterial() override { return m_material; }
    ShadingParams* getShadingParams() override { return &m_shadingParams; }
    void sync(Material* material, const ShadingParams& params);

private:
    Material* m_material = nullptr;
    std::shared_ptr<Material> m_owner;
    ShadingParams m_shadingParams;
    uint64_t m_revision = 0;
};

class Material : public MaterialBinding, public std::enable_shared_from_this<Material>
{
public:
    Material();
    Material* getMaterial() override { return this; }
    ShadingParams* getShadingParams() override { return &m_shadingParams; }
    static std::string assetKey(const std::string& path);
    Material(const Material& other) = default;
    Material * clone() const;
    void loadFromFile(std::string filePath);
    void loadFromJson(rapidjson::Value& doc, std::string envFolder);

    static Material * getFromLib(std::string name);
    static Material * getFromFile(std::string filePath, const std::string& folder = {});

    MaterialTechnique& getTechnique(MaterialTechniqueType type);
    const MaterialTechnique& getTechnique(MaterialTechniqueType type) const;
    std::vector<MaterialTechniqueType> getTechniqueTypes() const;
    MaterialTechnique& getDefaultTechnique();
    const MaterialTechnique& getDefaultTechnique() const;
    ShaderProgram * getProgram() const;
    unsigned int getMapSlot(std::string mapName);
    bool getIsCullFace() const;
    void setIsCullFace(bool newVal);
    void setIsCullFace(MaterialTechniqueType type, bool newVal);
    RenderFlag::CullMode getCullMode() const;
    void setCullMode(RenderFlag::CullMode newCullMode);
    void setCullMode(MaterialTechniqueType type, RenderFlag::CullMode newCullMode);
    bool isIsDepthTestEnable() const;
    void setIsDepthTestEnable(bool isDepthTestEnable);
    void setIsDepthTestEnable(MaterialTechniqueType type, bool isDepthTestEnable);
    bool isIsDepthWriteEnable() const;
    void setIsDepthWriteEnable(bool isDepthWriteEnable);
    void setIsDepthWriteEnable(MaterialTechniqueType type, bool isDepthWriteEnable);
    bool isEnableInstanced() const;
    void setIsEnableInstanced(bool isEnableInstanced);
    void setIsEnableInstanced(MaterialTechniqueType type, bool isEnableInstanced);
    RenderFlag::BlendingFactor getFactorSrc() const;
    void setFactorSrc(RenderFlag::BlendingFactor factorSrc);
    void setFactorSrc(MaterialTechniqueType type, RenderFlag::BlendingFactor factorSrc);
    RenderFlag::BlendingFactor getFactorDst() const;
    void setFactorDst(RenderFlag::BlendingFactor factorDst);
    void setFactorDst(MaterialTechniqueType type, RenderFlag::BlendingFactor factorDst);
    bool isIsEnableBlend() const;
    void setIsEnableBlend(bool isEnableBlend);
    void setIsEnableBlend(MaterialTechniqueType type, bool isEnableBlend);
    PrimitiveTopology getPrimitiveTopology() const;
    void setPrimitiveTopology(PrimitiveTopology newTopology);
    void setPrimitiveTopology(MaterialTechniqueType type, PrimitiveTopology newTopology);
    RasterFillMode getRasterFillMode() const;
    void setRasterFillMode(RasterFillMode newMode);
    void setRasterFillMode(MaterialTechniqueType type, RasterFillMode newMode);
    DrawPassType getDrawPassType() const;
    void setDrawPassType(DrawPassType drawPassType);
    void setDefaultVar(std::string name, const float& value);
    void setDefaultVar(std::string name, const int& value);
    void setDefaultVar(std::string name, const vec2& value);
    void setDefaultVar(std::string name, const vec3& value);
    void setDefaultVar(std::string name, const vec4& value);
    void setDefaultTex(std::string name, Texture* texture);
    uint32_t getMutationFlag() const;
    uint32_t getMaterialFlag() const;
    const std::string& getFullDescriptionStr() const;
    void reload();

private:
    friend class MaterialInstance;

    void applyDefinitionOverrides(rapidjson::Value& doc, const std::string& folder);
    void loadTechnique(MaterialTechnique& technique, rapidjson::Value& doc, std::string envFolder, const MaterialTechnique& defaultRenderState);
    void updateTechniqueFullDescriptionStr(MaterialTechnique& technique);
    void updateFullDescriptionStr();

    std::string m_sourcePath;
    std::string m_name;
    ShadingParams m_shadingParams;
    std::unordered_map<std::string, unsigned int> m_texSlotMap;
    std::unordered_map<MaterialTechniqueType, MaterialTechnique> m_techniques;
    DrawPassType m_drawPassType;
};

} // namespace tzw

#endif // TZW_MATERIAL_H
