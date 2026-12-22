#pragma once
#define NOMINMAX 1
#include "../Rendering/RenderFlag.h"
#include "../Engine/EngineDef.h"
#include "Shader/ShaderSource.h"
#include <string>

#define VK_USE_PLATFORM_WIN32_KHR
#include "vulkan/vulkan.h"
#include "vulkan/vk_sdk_platform.h"
#include "Rendering/RenderPath.h"

#include <vector>
#include "RenderBackEndBase.h"
#include "vk/DevicePipelineVK.h"

#include <unordered_map>
#include "Rendering/RenderCommand.h"
#include <EngineSrc\BackEnd\vk\DeviceItemBufferPoolVK.h>
#include "vk/DeviceMemoryPoolVK.h"
#include "vk/DeviceRenderPassVK.h"
#include "vk/DeviceFrameBufferVK.h"
#include <set>
#include "vk/DeviceRenderStageVK.h"
#include <unordered_set>
#include "DeviceRenderCommand.h"
#include "vk/DeviceRenderCommandVK.h"
class GLFW_BackEnd;
#define DEMO_TEXTURE_COUNT 1
#define CHECK_VULKAN_ERROR(a, b) {if(b){printf(a, b);abort();}}
#define VK_CHECK_RESULT(func) {VkResult result = func; if(result !=VK_SUCCESS) {abort();}}
namespace tzw {

class DeviceTextureVK;
class DeviceBufferVK;
class DeviceShaderCollectionVK;
class SpherePrimitive;
typedef struct {
    VkImage image;
    VkCommandBuffer cmd;
    VkImageView view;
} SwapchainBuffers;
struct texture_object {
    VkSampler sampler;

    VkImage image;
    VkImageLayout imageLayout;

    VkDeviceMemory mem;
    VkImageView view;
    int32_t tex_width, tex_height;
};

struct FrameBufferAttachmentVK {
	VkImage image;
	VkDeviceMemory mem;
	VkImageView view;
	VkFormat format;
};
struct ItemUniform
{
    alignas(16) Matrix44 wvp;
    alignas(16) Matrix44 wv;
    alignas(16) Matrix44 world;
    alignas(16) Matrix44 view;
    alignas(16) Matrix44 projection;
    alignas(16) vec4 outlineColor;
    alignas(16) vec4 tint;
};
struct FrameBufferVK{
	int32_t width, height;
	VkFramebuffer frameBuffer;
	FrameBufferAttachmentVK position, normal, albedo;
	FrameBufferAttachmentVK depth;
	VkRenderPass renderPass;
};
struct VulkanPhysicalDevices {
    std::vector<VkPhysicalDevice> m_devices;
    std::vector<VkPhysicalDeviceProperties> m_devProps;
    std::vector< std::vector<VkQueueFamilyProperties> > m_qFamilyProps;
    std::vector< std::vector<VkBool32> > m_qSupportsPresent;
    std::vector< std::vector<VkSurfaceFormatKHR> > m_surfaceFormats;
    std::vector<VkSurfaceCapabilitiesKHR> m_surfaceCaps;
};


class VKRenderBackEnd:public Singleton<VKRenderBackEnd>, public RenderBackEndBase
{
public:
    VKRenderBackEnd();
    void initDevice(GLFWwindow * window) override;
    VkInstance & getVKInstance();
    void setVKSurface(const VkSurfaceKHR & surface);
    VkSurfaceKHR &getVKSurface();
    void initDevices();
    void RenderScene();
    DeviceTexture * loadTexture_imp(const unsigned char* buf, size_t buffSize, unsigned int loadingFlag) override;
    DeviceTexture * loadTextureRaw_imp(const unsigned char* buf, int width, int height, ImageFormat byte_size, unsigned int loadingFlag) override;
    DeviceShaderCollection * createShader_imp() override;
    DeviceBuffer * createBuffer_imp() override;
    DevicePipeline * createPipeline_imp() override;
    virtual DeviceMaterial * createDeviceMaterial_imp() override;

    DeviceRenderPass * createDeviceRenderpass_imp() override;
	DeviceRenderStage * createRenderStage_imp() override;
	DeviceFrameBuffer * createFrameBuffer_imp() override;
    VkDevice getDevice();
    void setShaderDebugOptions(ShaderDebugOptions options) { m_shaderDebug = options; }
    ShaderDebugOptions getShaderDebugOptions() const { return m_shaderDebug; }
    void nameDebugObject(VkObjectType type, uint64_t handle, const std::string& name) const;
    VkDescriptorPool & getDescriptorPool();
    DeviceItemBufferPoolVK * getItemBufferPool();

//helper
    bool memory_type_from_properties(uint32_t typeBits, VkFlags requirements_mask, uint32_t *typeIndex);
	void copyBuffer(VkBuffer srcBuffer, VkBuffer dstBuffer, VkDeviceSize size);
    void transitionImageLayoutUseBarrier(VkCommandBuffer cmd, DeviceTextureVK * texture,
        VkImageLayout oldLayout, VkImageLayout newLayout, int mipBase, int mipCount);
    void transitionImageLayoutUseBarrier(VkCommandBuffer cmd, DeviceTextureVK * texture,
        VkImageLayout oldLayout, VkImageLayout newLayout,
        VkPipelineStageFlags srcStage, VkAccessFlags srcAccess,
        VkPipelineStageFlags dstStage, VkAccessFlags dstAccess,
        int mipBase, int mipCount);
	void transitionImageLayout(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, VkImageAspectFlags aspectFlags = VK_IMAGE_ASPECT_COLOR_BIT, int baseMipLevel = 0, int levelCount = 1);
	void copyBufferToImage(VkBuffer buffer, VkImage image, uint32_t width, uint32_t height, VkImageAspectFlags aspectFlags = VK_IMAGE_ASPECT_COLOR_BIT, int mipLevel = 0);
    const VkSurfaceFormatKHR& GetSurfaceFormat() const;
    const VkSurfaceCapabilitiesKHR GetSurfaceCaps() const;
    const VkPhysicalDevice& GetPhysDevice();
    const VulkanPhysicalDevices GetPhysDeviceWrapper();
    VkPhysicalDeviceProperties GetPhysDeviceProperties();
	void createImage(uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImage& image, VkDeviceMemory& imageMemory, int mipLevels = 1, uint32_t depth = 1);
	VkImageView VKRenderBackEnd::createImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,int baseMipLevel = 0, int levelCount = 1, VkComponentSwizzle alpha = VK_COMPONENT_SWIZZLE_IDENTITY, uint32_t depth = 1);
    void createVKBuffer(size_t size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer&buffer, VkDeviceMemory& bufferMemory);
    DeviceMemoryPoolVK * getMemoryPool();
    DeviceTexture* createTexture_imp(const DeviceTextureDesc& desc) override;
    VkFormat getFormat(ImageFormat imageFormat);

	VkCommandBuffer beginSingleTimeCommands();
	void endSingleTimeCommands(VkCommandBuffer commandBuffer);
	void waitForRenderIdle() override;
    bool executeCommandList(const DeviceCommandList& list) override;
    FrameStatus prepareFrame() override;
	void endFrame(RenderPath * renderPath) override;
    DeviceRenderCommand* getGeneralCommandBuffer();
	void beginGeneralCommandBuffer();
	void endGeneralCommandBuffer();
    void clearCommandBuffer();
    std::unordered_map<MaterialInstance *, DevicePipelineVK *> & getPipelinePool();
    void getStageAndAcessMaskFromLayOut(VkImageLayout layout, VkPipelineStageFlags & stage, VkAccessFlags & access);
    void updateItemDescriptor(VkDescriptorSet itemDescSet, MaterialInstance * mat, size_t m_offset, size_t bufferRange);
    void blitTexture(VkCommandBuffer command, DeviceTextureVK * srdTex, DeviceTextureVK * dstTex, vec2 size, VkImageLayout srcLayout, VkImageLayout dstLayout);
    DeviceFrameBufferVK * createSwapChainFrameBuffer(int index);
    int getCurrSwapIndex() override;
    DeviceFrameBuffer* getSwapChainFrameBuffer(unsigned int imageIndex) override;
    unsigned int getSwapChainImageCount() const override;
    DeviceRenderPassVK* getScreenRenderPass();
    void beginDebugRegion(VkCommandBuffer cmd, const char * labelStr);
    void endDebugRegion(VkCommandBuffer cmd);
    bool isSwapChainSRGB() const override;
    bool requestScreenshot(const std::string& path) override;
    bool isWireframeRasterModeSupported() const override;

    void setIsEnableValidation(bool newVal) {m_isEnableValidation = newVal;};
private:
    
    void VulkanEnumExtProps(std::vector<VkExtensionProperties>& ExtProps);
    void CreateInstance();
    void VulkanGetPhysicalDevices(const VkInstance& inst, const VkSurfaceKHR& Surface, VulkanPhysicalDevices& PhysDevices);
    void SelectPhysicalDevice();
    VkResult TryCreateLogicalDevice(VkPhysicalDevice device, uint32_t queueFamily);
    void createSwapChain();
    bool recreateSwapChain();
    void createPresentSemaphores();
    void CreateCommandBuffer();
    void RecordCommandBuffers();


    void CreateRenderPass();
    void CreateTextureToScreenRenderPass();
    void CreateDerrferredRenderPass();
    void createDeferredFrameBuffer();
    	// Create a frame buffer attachment
	void createAttachment(
		VkFormat format,
		VkImageUsageFlagBits usage,
		FrameBufferAttachmentVK *attachment);
    void CreateFramebuffer();
    void CreateShaders();
    void CreatePipeline();
    void CreateUiniform();
    void CreateVertexBufferDescription(std::vector<VkVertexInputAttributeDescription> & attributeDecription);

    void CreateVertexBuffer();
    void CreateIndexBuffer();
    void CreateDescriptorSetLayout();
    void createDescriptorPool();
    void createDescriptorSets();
    
	void createTextureImage();
	void createTextureImageView();
	void createTextureSampler();
	void createDepthResources();

    void createCommandBufferForGeneral(int size);
    void createCommandBufferPoolForGeneral();
	

    void VKRenderBackEnd::createSyncObjects();
    void initImguiStuff();

    void initVMAPool();

    void shadowPass();
    DeviceFrameBufferVK * getScreenFrameBuffer();
	//depth resource
	VkImage depthImage;
    VkDeviceMemory depthImageMemory;
    VkImageView depthImageView;
	std::vector<uint16_t> indices;
    VkInstance m_inst;
    VkSurfaceKHR m_surface;
    GLFWwindow* m_window = nullptr;
    VkSwapchainKHR m_swapChainKHR = VK_NULL_HANDLE;
    bool m_swapChainDirty = false;
    VkPresentModeKHR m_presentMode = VK_PRESENT_MODE_FIFO_KHR;
    VkQueue m_queue;
    VulkanPhysicalDevices m_physicsDevices;
    std::vector<VkCommandBuffer> m_cmdBufs;
    std::vector<std::vector<DeviceRenderCommandVK>> m_generalCmdBuff;
    VkCommandPool m_cmdBufPool;
    VkCommandPool m_generalCmdBufPool;
    std::vector<VkImage> m_images;
    std::string m_screenshotPath;
    VkDevice m_device;
    unsigned m_gfxDevIndex;
    unsigned m_gfxQueueFamily;
    std::vector<VkImageView> m_views;
    VkRenderPass m_gbufferRenderPass;
    DeviceShaderCollectionVK *m_shader;
    VkPipeline m_pipeline;
    DeviceBufferVK * m_vertexBuffer;
    DeviceBufferVK * m_indexBuffer;

    //VkBuffer vertexBuffer;
    //VkBuffer indexBuffer;
    std::vector<VkBuffer> uniformBuffers;
    VkDescriptorPool descriptorPool;
    VkDescriptorSetLayout descriptorSetLayout;
    std::vector<VkDescriptorSet> descriptorSets;
    std::vector<VkDeviceMemory> uniformBuffersMemory;
    VkPhysicalDeviceMemoryProperties memory_properties;
    VkPipelineLayout pipelineLayout;
    std::vector<DeviceFrameBufferVK *> m_screenFrameBuffer;

	VkSampler textureSampler;
    DeviceTextureVK * m_myTexture;
    //sync
    std::vector<VkSemaphore> imageAvailableSemaphores;
    std::vector<VkSemaphore> renderFinishedSemaphores;
    std::vector<VkFence> inFlightFences;
    std::vector<VkFence> imagesInFlight;
    size_t currentFrame = 0;
    VkDebugUtilsMessengerEXT debugMessenger;

    VkDebugReportCallbackEXT callback;
    //renderer
    std::unordered_map<MaterialInstance *, DevicePipelineVK *>m_matPipelinePool;

    DeviceItemBufferPoolVK * m_itemBufferPool;
    DeviceMemoryPoolVK * m_memoryPool;
    DeviceRenderPassVK * m_screenRenderPass;
    std::unordered_set<DevicePipelineVK *> m_fuckingObjList;
    unsigned m_imageIndex;
    std::vector<unsigned> m_commandBufferIndex;
    RenderPath * m_renderPath;
    std::vector<DeviceTextureVK *> m_screenTexs;
    DeviceTextureVK * m_screenDepth;
    bool m_isEnableValidation = false;
    ShaderDebugOptions m_shaderDebug;
    bool m_isWireframeRasterModeSupported = false;
};

} // namespace tzw
