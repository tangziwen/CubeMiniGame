#pragma once
#include "../Rendering/RenderFlag.h"
#include "../Rendering/ImageFormat.h"
#include <string>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>
#include "DeviceResource.h"
class GLFWwindow;

namespace tzw {
class DeviceTexture;
struct DeviceTextureDesc;
class DeviceRenderCommand;
class DeviceCommandList;
class DeviceShaderCollection;
class DeviceBuffer;
class RenderPath;
class DeviceRenderPass;
class DeviceRenderStage;
class DeviceFrameBuffer;
class DevicePipeline;
class DeviceMaterial;
enum class FrameStatus { Ready, Skipped, SwapChainRecreated };

class RenderBackEndBase
{
public:
	virtual void initDevice(GLFWwindow * window);
	virtual DeviceTexture * loadTexture_imp(const unsigned char* buf, size_t buffSize, unsigned int loadingFlag);
	virtual DeviceTexture * loadTextureRaw_imp(const unsigned char* buf, int width, int height, ImageFormat format, unsigned int loadingFlag)= 0;
	// Creates an empty texture in Undefined state; the caller owns it.
	virtual DeviceTexture* createTexture_imp(const DeviceTextureDesc& desc) { return nullptr; }
	virtual bool isSwapChainSRGB() const { return false; }
    // Queue a PNG of the next presented frame, after screen composition.
    virtual bool requestScreenshot(const std::string& path) { return false; }
	virtual bool isWireframeRasterModeSupported() const { return false; }
	virtual DeviceShaderCollection * createShader_imp() = 0;
	virtual DeviceBuffer * createBuffer_imp() = 0;
	virtual DeviceRenderPass * createDeviceRenderpass_imp() = 0;
	virtual DevicePipeline * createPipeline_imp() = 0;
	virtual DeviceRenderStage * createRenderStage_imp() = 0;
	virtual DeviceFrameBuffer * createFrameBuffer_imp() = 0;
	virtual DeviceMaterial * createDeviceMaterial_imp();
	virtual DeviceRenderCommand* getGeneralCommandBuffer() { return nullptr; }
	virtual DeviceFrameBuffer* getSwapChainFrameBuffer(unsigned int imageIndex) { return nullptr; }
	virtual unsigned int getSwapChainImageCount() const { return 0; }
	virtual int getCurrSwapIndex() { return 0; }
    void retireResource(DeviceResource* resource);
    void releaseRetiredResources();
    void setFrameWait(const std::function<void()>& wait) { m_frameWait = wait; }
    void waitForFrameResources() { if (m_frameWait) m_frameWait(); }
    virtual bool executeCommandList(const DeviceCommandList& list) { return false; }
	virtual void waitForRenderIdle() {}
	virtual FrameStatus prepareFrame() = 0;
	virtual void endFrame(RenderPath * renderPath) = 0;
private:
    std::function<void()> m_frameWait;
    std::mutex m_retiredMutex;
    std::vector<std::unique_ptr<DeviceResource>> m_retiredResources;
}; // namespace tzw
}