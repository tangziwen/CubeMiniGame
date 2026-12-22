#pragma once
#include "DeviceResource.h"
#include "DeviceShader.h"

namespace tzw
{

class DeviceShaderCollection : public DeviceResource
{
public:
	virtual ~DeviceShaderCollection() = default;
	virtual void addShader(const unsigned char * buff, size_t size, DeviceShaderType type, const ShaderSource& shaderSource, const ShaderDefines& defines = {}) = 0;
	virtual bool create() = 0;
	virtual bool finish() = 0;
	unsigned int m_uid;//temporally for opengl

};
};

