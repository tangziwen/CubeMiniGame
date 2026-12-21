#pragma once
#include "../DeviceShader.h"
#include "vulkan/vulkan.h"
namespace tzw
{
	class DeviceShaderVK: public DeviceShader
	{
	public:
        // DXC maps sN to binding N + SamplerBindingOffset in the same descriptor set as tN.
        static constexpr unsigned SamplerBindingOffset = 32;
        bool compileAndReflect(const void* source, size_t size, DeviceShaderType type,
            const ShaderSource& shaderSource, std::vector<uint32_t>& byteCode,
            const ShaderDefines& defines = {}, ShaderDebugOptions debug = {});
		~DeviceShaderVK() override;
		void compile(const unsigned char * buff, size_t size, DeviceShaderType type, const ShaderSource& shaderSource, const ShaderDefines& defines = {}) override;
		VkShaderModule getRawModule() { return m_rawModule;}
        const std::string& getDebugName() const { return m_debugName; }
        const char* getEntryPoint() const { return m_entryPoint.c_str(); }
    protected:
        std::string m_entryPoint;
        std::string m_debugName;
		VkShaderModule m_rawModule = VK_NULL_HANDLE;
	};

}