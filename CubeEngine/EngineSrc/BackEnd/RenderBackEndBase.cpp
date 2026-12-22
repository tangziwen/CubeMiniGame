#include "RenderBackEndBase.h"
#include "Engine/Engine.h"

namespace tzw
{
    void g_RetireDeviceResource(DeviceResource* resource)
    {
        if (!resource) return;
        auto* backend = Engine::shared()->getRenderBackEnd();
        if (backend) backend->retireResource(resource);
        else delete resource;
    }

    void RenderBackEndBase::retireResource(DeviceResource* resource)
    {
        std::unique_ptr<DeviceResource> owner(resource);
        if (!m_frameWait) return;
        std::lock_guard<std::mutex> lock(m_retiredMutex);
        m_retiredResources.push_back(std::move(owner));
    }

    void RenderBackEndBase::releaseRetiredResources()
    {
        std::vector<std::unique_ptr<DeviceResource>> retired;
        {
            std::lock_guard<std::mutex> lock(m_retiredMutex);
            retired.swap(m_retiredResources);
        }
        // Preserve ownership order (stages before shaders, framebuffers before passes).
        for (auto& resource : retired) resource.reset();
    }

	void RenderBackEndBase::initDevice(GLFWwindow* window)
	{
	}
	DeviceTexture* RenderBackEndBase::loadTexture_imp(const unsigned char* buf, size_t buffSize, unsigned int loadingFlag)
	{
		return nullptr;
	}
	DeviceMaterial * RenderBackEndBase::createDeviceMaterial_imp()
	{
		return nullptr;
	}
} // namespace tzw

