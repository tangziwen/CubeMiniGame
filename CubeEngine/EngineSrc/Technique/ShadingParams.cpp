#include "ShadingParams.h"
namespace tzw
{

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void ShadingParams::setVar(std::string name, const Matrix44 & value)
{
    getVar(name)->setM(value);
}

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void ShadingParams::setVar(std::string name, const float &value)
{
    getVar(name)->setF(value);
}

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void ShadingParams::setVar(std::string name, const int &value)
{
    getVar(name)->setI(value);
}

void ShadingParams::setVar(std::string name, const vec2 & value)
{
    getVar(name)->setV2(value);
}

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void ShadingParams::setVar(std::string name, const vec3 &value)
{
    getVar(name)->setV3(value);
}

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void ShadingParams::setVar(std::string name, const vec4 & value)
{
    getVar(name)->setV4(value);
}

void ShadingParams::setVar(std::string name, const TechniqueVar &value)
{
	TechniqueVar var = value;
	//m_varList.insert(std::make_pair(name, var));
	m_varList[name] = var;
    ++m_revision;
}

/**
 * @brief Technique::setTex 设置Technique的纹理变量
 * @param name 采样器名称
 * @param texture 纹理对象
 * @param id 纹理单元ID
 * @note 纹理是一种特殊的变量，因此只能使用该接口进行设置，要提交一份纹理给shader访问，首先必须要指明其纹理的名称——通过参数texture
 * 其次要指定其在shader里采样器的名字——通过参数name，最后还要知道当前纹理需要占用显卡的第几个纹理单元（也是采样器对象的值）——通过参数id，通常来说，默认情况下
 * Opengl会打开第一个纹理单元，因此该函数的id参数的默认值0
 */
void ShadingParams::setTex(std::string name, Texture *texture, int id)
{
    getVar(name)->setT(texture, id);
}


Texture* ShadingParams::getTex(std::string name)
{
    const auto* var = findVar(name);
    return var && var->type == TechniqueVar::Type::Texture ? var->data.rawData.texInfo.tex : nullptr;
}

const TechniqueVar* ShadingParams::findVar(const std::string& name) const
{
    const auto local = m_varList.find(name);
    if(local != m_varList.end())
        return &local->second;
    return m_parent ? m_parent->findVar(name) : nullptr;
}

TechniqueVar* ShadingParams::getVar(std::string name)
{
    ++m_revision;
    // A writable reference edits the local value, including when inherited.
    auto [it, inserted] = m_varList.try_emplace(name);
    if(inserted && m_parent)
    {
        if(const auto* inherited = m_parent->findVar(name))
            it->second = *inherited;
    }
    return &it->second;
}

std::unordered_map<std::string, TechniqueVar> ShadingParams::getVarList() const
{
    if(!m_parent)
        return m_varList;
    auto values = m_parent->getVarList();
    for(const auto& entry : m_varList)
        values[entry.first] = entry.second;
    return values;
}

bool ShadingParams::isVarExist(std::string name)
{
    return findVar(name) != nullptr;
}

}