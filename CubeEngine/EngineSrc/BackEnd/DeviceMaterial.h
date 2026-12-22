#pragma once
#include "DeviceResource.h"
#include <string>
#include "Math/vec2.h"
#include "Rendering/ImageFormat.h"
#include "Technique/MaterialTechnique.h"

namespace tzw
{
struct RenderViewData;
class MaterialBinding;
class ShadingParams;
class DeviceDescriptor;
class DeviceShaderCollection;
class DeviceMaterial : public DeviceResource
{
public:
	virtual ~DeviceMaterial() = default;
	virtual DeviceDescriptor * getMaterialDescriptorSet() = 0;
	virtual void updateUniform() = 0;
	virtual void initCompute(DeviceShaderCollection * shader) = 0;
	virtual void init(MaterialBinding* material, MaterialTechniqueType techniqueType = MaterialTechniqueType::Default) = 0;
	virtual void updateUniformSingle(std::string name, void * buff, size_t size) =0;
	virtual void updateMaterialDescriptorSet() = 0;
	MaterialBinding * getMat()
	{
		return m_mat;
	}
	ShadingParams * getShadingParams()
	{
		return m_shadingParams;
	}
	void setShadingParams(ShadingParams * params){ m_shadingParams = params;}
    void setView(const RenderViewData* data, vec2 size) { m_viewData = data; m_viewSize = size; }
protected:
	const RenderViewData* m_viewData = nullptr;
	vec2 m_viewSize = vec2(0, 0);
	MaterialBinding * m_mat = nullptr;
	ShadingParams * m_shadingParams = nullptr;
};


};

