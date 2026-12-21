#pragma once

#include "../DeviceShaderCollection.h"
namespace tzw
{

class DeviceShaderGL : public DeviceShaderCollection
{
public:
	void addShader(const unsigned char * buff, size_t size, DeviceShaderType type, const ShaderSource& shaderSource, const ShaderDefines& defines = {}) override;
	bool create() override;
	bool finish() override;
};
};

