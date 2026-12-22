#include "MaterialInstance.h"
#include "Material.h"
#include <utility>
#include <stdlib.h>
#include "../Shader/ShaderMgr.h"
#include "../BackEnd/RenderBackEnd.h"

#include "../Interface/Drawable3D.h"
#include "EngineSrc/3D/Effect/EffectMgr.h"
#include "Utility/log/Log.h"
#include "EngineSrc/Shader/ShaderMgr.h"
#include "2D/IMGUISystem.h"
#include "Texture/TextureMgr.h"
#include "Engine/Engine.h"
#include "Scene/SceneMgr.h"
#include <sstream> 

namespace tzw {
MaterialInstance::MaterialInstance(): m_material(nullptr)
{
}

void MaterialInstance::loadFromMaterial(std::string name)
{
	//tlog("load MaterialInstance %s\n", name.c_str());
	applyMaterial(Material::getFromLib(name));
	//tlog("load MaterialInstance finished %s\n", name.c_str());
}

void MaterialInstance::loadFromMaterial(Material * material)
{
	applyMaterial(material);
}

void MaterialInstance::applyMaterial(Material * material)
{
	if(!material)
	{
		tlog("[error] bad material!!!");
		abort();
	}

	m_material = material;
	if(material != m_uniqueMaterial.get())
        m_uniqueMaterial.reset();
	m_name = material->m_name;

	m_shadingParams.inherit(material->m_shadingParams);
}

MaterialInstance *MaterialInstance::createFromMaterial(std::string name)
{
	auto mat = new MaterialInstance();
	mat->loadFromMaterial(name);
	return mat;
}

MaterialInstance *MaterialInstance::createFromMaterial(Material * material)
{
	auto mat = new MaterialInstance();
	mat->loadFromMaterial(material);
	return mat;
}

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void MaterialInstance::setVar(std::string name, const Matrix44 & value)
{
	m_shadingParams.setVar(name, value);
}

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void MaterialInstance::setVar(std::string name, const float &value)
{
	m_shadingParams.setVar(name, value);
}

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void MaterialInstance::setVar(std::string name, const int &value)
{
	m_shadingParams.setVar(name, value);
}

 void MaterialInstance::setVar(std::string name, const vec2 & value)
 {
	 m_shadingParams.setVar(name, value);
 }

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void MaterialInstance::setVar(std::string name, const vec3 &value)
{
	m_shadingParams.setVar(name, value);
}

/**
 * @brief Technique::setVar 设置Technique的变量
 * @param name 变量的类型
 * @param value 值
 * @note Technique会自动缓存这些变量，只要Technique还在生存周期内，这些值都会不断的提交到shader
 */
void MaterialInstance::setVar(std::string name, const vec4 & value)
{
	m_shadingParams.setVar(name, value);
}

void MaterialInstance::setVar(std::string name, const TechniqueVar &value)
{
	m_shadingParams.setVar(name, value);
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
void MaterialInstance::setTex(std::string name, Texture *texture, int id)
{
	m_shadingParams.setTex(name, texture, id);

}

Texture* MaterialInstance::getTex(std::string name)
{
	return m_shadingParams.getTex(name);
}

/**
 * @brief Technique::use 使用当前technique所维护的shader进行渲染，并将technique维护的所有值提交到
 * shader端
 */
void MaterialInstance::use(ShaderProgram * extraProgram)
{
	ShaderProgram * program = getProgram();
	if (extraProgram)
	{
		program = extraProgram;
	}
	program->use();
	/*
	for(auto &i : m_varList)
	{
		//need to convert to alias
		const std::string &name = i.first;//getAlias(i->first);
		TechniqueVar* var = &i.second;

		//extra semantic pass
		switch(var->type)
		{
			case TechniqueVar::Type::Float:
				program->setUniformFloat(name.c_str(),var->data.rawData.f);
			break;
			case TechniqueVar::Type::Integer:
				program->setUniformInteger(name.c_str(),var->data.rawData.i);
			break;
			case TechniqueVar::Type::Matrix:
				program->setUniformMat4v(name.c_str(),var->data.rawData.m.data());
			break;
			case TechniqueVar::Type::Vec4:
				{
					auto v = var->data.rawData.v4;
					program->setUniform4Float(name.c_str(),v);
				}
			break;
			case TechniqueVar::Type::Vec3:
				{
					auto v = var->data.rawData.v3;
					program->setUniform3Float(name.c_str(),v);
				}
			break;
			case TechniqueVar::Type::Vec2:
				{
					auto v = var->data.rawData.v2;
					program->setUniform2Float(name.c_str(),v.x,v.y);
				}
			break;
			case TechniqueVar::Type::Texture:
				{
					//first bind the texture obj to specified texture unit
					//then pass the texture unit index to the shader's specified sampler.
					auto tex = var->data.rawData.texInfo.tex;
					if(!tex)//use default texture to avoid problem
					{
						tex = TextureMgr::shared()->getByPath("Texture/BuiltInTexture/defaultBaseColor.png");
					}
					auto id = getMapSlot(name);
					RenderBackEnd::shared()->bindTexture2DAndUnit(id,tex->handle()->m_uid,tex->getType());
					program->setUniformInteger(name.c_str(),id);
				}
			break;
			case TechniqueVar::Type::Semantic:
				{

					handleSemanticValuePassing(var, name, program);
				}
			break;
			case TechniqueVar::Type::Invalid:
				{
					// do nothing
				}
			break;
		}
	}
	*/
}


unsigned int MaterialInstance::getMapSlot(std::string mapName)
{
	return m_material->getMapSlot(mapName);
}


ShaderProgram *MaterialInstance::getProgram() const
{
	return m_material->getProgram();
}


MaterialInstance *MaterialInstance::clone()
{
	auto mat = new MaterialInstance();
    if(m_uniqueMaterial)
        mat->m_uniqueMaterial.reset(m_uniqueMaterial->clone());
    mat->m_material = mat->m_uniqueMaterial ? mat->m_uniqueMaterial.get() : m_material;
    mat->m_shadingParams = m_shadingParams;
	mat->m_name = m_name;
	return mat;
}

void MaterialInstance::reload()
{
    if (m_uniqueMaterial) ensureUniqueMaterial();
	m_material->reload();
}

bool MaterialInstance::getIsCullFace()
{
	return m_material->getIsCullFace();
}

RenderFlag::CullMode MaterialInstance::getCullMode()
{
	return m_material->getCullMode();
}

const TechniqueVar* MaterialInstance::get(const std::string& name) const
{
    return m_shadingParams.findVar(name);
}

void MaterialInstance::inspect()
{
    for(const auto& entry : m_shadingParams.getVarList())
    {
        const auto& var = entry.second;
        if(var.type == TechniqueVar::Type::Float)
        {
            float value = var.data.rawData.f;
            bindFloat(entry.first, &value, var.data.f_min, var.data.f_max, "%.2f");
            if(value != var.data.rawData.f)
                setVar(entry.first, value);
        }
    }
}

void MaterialInstance::inspectIMGUI(std::string name, float min, float max, const char * fmt /*= "%.2f"*/)
{
	const auto* value = m_shadingParams.findVar(name);
    if(!value || value->type != TechniqueVar::Type::Float)
        return;
    float number = value->data.rawData.f;
    if(ImGui::SliderFloat(name.c_str(), &number, min, max, fmt))
        setVar(name, number);
}

void MaterialInstance::inspectIMGUI_Color(std::string name)
{
	const auto* value = m_shadingParams.findVar(name);
    if(!value || value->type != TechniqueVar::Type::Vec3)
        return;
    auto src = value->data.rawData.v3;
    ImVec4 color = ImVec4(src.x, src.y, src.z, 1.0);
	static bool alpha_preview = false;
	static bool alpha_half_preview = false;
	static bool drag_and_drop = true;
	static bool options_menu = true;
	static bool hdr = false;
	int misc_flags = (hdr ? ImGuiColorEditFlags_HDR : 0) | (drag_and_drop ? 0 : 1<<9) | (alpha_half_preview ? ImGuiColorEditFlags_AlphaPreviewHalf : (alpha_preview ? ImGuiColorEditFlags_AlphaPreview : 0)) | (options_menu ? 0 : ImGuiColorEditFlags_NoOptions);
	if(ImGui::ColorEdit3(name.c_str(), (float*)&color, misc_flags))
        setVar(name, vec3(color.x, color.y, color.z));
}

void MaterialInstance::handleSemanticValuePassing(TechniqueVar * val, const std::string name, ShaderProgram * program)
{
	switch(val->semantic)
	{
		case TechniqueVar::SemanticType::NO_SEMANTIC: break;
        case TechniqueVar::SemanticType::WIN_SIZE:
		{
        	program->setUniform2Float(name.c_str(), Engine::shared()->winSize());
        }
		break;
		case TechniqueVar::SemanticType::ModelViewProj: break;
		case TechniqueVar::SemanticType::Model: break;
		case TechniqueVar::SemanticType::View: break;
		case TechniqueVar::SemanticType::Project: break;
		case TechniqueVar::SemanticType::InvertedProj: break;
		case TechniqueVar::SemanticType::CamPos:
		{
			program->setUniform3Float(name.c_str(), g_GetCurrScene()->defaultCamera()->getWorldPos());
		}
		break;
        case TechniqueVar::SemanticType::InvertedViewProj:
		{
			auto currScene = g_GetCurrScene();
			auto cam = currScene->defaultCamera();
        	program->setUniformMat4v(name.c_str(), cam->getViewProjectionMatrix().inverted().data());
        }
		break;
		case TechniqueVar::SemanticType::CamDir:
		{
			program->setUniform3Float(name.c_str(), g_GetCurrScene()->defaultCamera()->getForward());
		}
		break;
		case TechniqueVar::SemanticType::CamInfo:
		{
			auto currScene = g_GetCurrScene();
			auto cam = currScene->defaultCamera();
        	program->setUniform4Float(name.c_str(), vec4(cam->getNear(), cam->getFar(), cam->getFov(), cam->getAspect()));
        }
		break;
		default: ;
	}
}

RenderFlag::BlendingFactor MaterialInstance::getFactorSrc() const
{
	return m_material->getFactorSrc();
}

RenderFlag::BlendingFactor MaterialInstance::getFactorDst() const
{
	return m_material->getFactorDst();
}

bool MaterialInstance::isIsEnableBlend() const
{
	return m_material->isIsEnableBlend();
}

uint32_t MaterialInstance::getMutationFlag()
{
	return m_material->getMutationFlag();
}

uint32_t MaterialInstance::getMaterialFlag()
{
	return m_material->getMaterialFlag();
}

const std::string& MaterialInstance::getFullDescriptionStr()
{
	return m_material->getFullDescriptionStr();
}

std::unordered_map<std::string, TechniqueVar> MaterialInstance::getVarList() const
{
	return m_shadingParams.getVarList();
}

PrimitiveTopology MaterialInstance::getPrimitiveTopology()
{
	return m_material->getPrimitiveTopology();
}

RasterFillMode MaterialInstance::getRasterFillMode()
{
	return m_material->getRasterFillMode();
}

DrawPassType MaterialInstance::getDrawPassType() const
{
	return m_material->getDrawPassType();
}

bool MaterialInstance::isIsDepthTestEnable() const
{
	return m_material->isIsDepthTestEnable();
}

bool MaterialInstance::isIsDepthWriteEnable() const
{
	return m_material->isIsDepthWriteEnable();
}

bool MaterialInstance::isEnableInstanced()
{
	return m_material->isEnableInstanced();
}

/**
 * @brief Technique::isExist 判断该Technique对象是否正在维护指定名称的变量
 * @param name 变量的名称
 * @return 存在返回true，反之false
 */
bool MaterialInstance::isExist(std::string name)
{
	return m_shadingParams.isVarExist(name);
}

ShadingParams * MaterialInstance::getShadingParams()
{
	return &m_shadingParams;
}

Material * MaterialInstance::getMaterial()
{
	return m_material;
}

const Material * MaterialInstance::getMaterial() const
{
	return m_material;
}

Material * MaterialInstance::ensureUniqueMaterial()
{
	if(!m_uniqueMaterial || m_uniqueMaterial.use_count() > 1)
	{
		m_uniqueMaterial.reset(m_material->clone());
		m_material = m_uniqueMaterial.get();
	}
	return m_material;
}

} // namespace tzw
