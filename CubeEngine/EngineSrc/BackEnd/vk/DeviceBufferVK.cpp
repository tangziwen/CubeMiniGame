#include "DeviceBufferVK.h"
#include "../VkRenderBackEnd.h"

namespace tzw
{
    DeviceBufferVK::DeviceBufferVK()
    {
        m_buffer = VK_NULL_HANDLE;
        m_memory = VK_NULL_HANDLE;
        m_alignment = 0;
        m_bufferSize = 0;
        m_isUsePool = false;
        m_offset = 0;
    }

    DeviceBufferVK::~DeviceBufferVK()
    {
        if(m_buffer == VK_NULL_HANDLE)
        {
            return;
        }

        if(m_isUsePool)
        {
            VKRenderBackEnd::shared()->getMemoryPool()->destroyBuffer(m_buffer, m_bufferInfo);
        }
        else
        {
            auto device = VKRenderBackEnd::shared()->getDevice();
            vkDestroyBuffer(device, m_buffer, nullptr);
            if(m_memory != VK_NULL_HANDLE)
            {
                vkFreeMemory(device, m_memory, nullptr);
            }
        }
        m_buffer = VK_NULL_HANDLE;
        m_memory = VK_NULL_HANDLE;
    }

    void DeviceBufferVK::allocate(void* data, size_t ammount)
    {
        allocateAndSet(ammount, data, ammount);
    }

    void DeviceBufferVK::allocateEmpty(size_t ammount)
    {
        if (m_buffer) VKRenderBackEnd::shared()->waitForFrameResources();
        if(!m_isUsePool)
        {
            allocateEmptySingleImp(ammount);
        }
        else
        {
            allocateEmptyPoolImp(ammount);
        }   
    }

    void DeviceBufferVK::allocateAndSet(size_t alloc_size, void* data, size_t ammount)
    {
        allocateEmpty(alloc_size);
        if (!ammount) return;
        map(0, ammount);
        copyFrom(data, ammount);
        unmap();
    }

    void DeviceBufferVK::allocateEmptySingleImp(size_t ammount)
    {
        VkResult res = VK_SUCCESS;
        auto device = VKRenderBackEnd::shared()->getDevice();
        if(m_buffer != VK_NULL_HANDLE && m_memory != VK_NULL_HANDLE && (ammount <= m_bufferSize))
        {
            return;
        }
        if (m_buffer != VK_NULL_HANDLE)
            vkDestroyBuffer(device, m_buffer, nullptr);
        if (m_memory != VK_NULL_HANDLE)
            vkFreeMemory(device, m_memory, nullptr);
        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        if(m_alignment > 0)
        {
            bufferInfo.size = ((ammount - 1) / m_alignment + 1) * m_alignment;
        }
        else
        {
            bufferInfo.size = ammount;
        }
        m_bufferSize = bufferInfo.size;
        if(m_type == DeviceBufferType::Vertex){
            bufferInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        
        }
        else if(m_type == DeviceBufferType::Index){
            bufferInfo.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        }
        else if(m_type == DeviceBufferType::Uniform){
            bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        }
        else if (m_type == DeviceBufferType::Readback)
        {
            bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        }
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        res = vkCreateBuffer(device, &bufferInfo, nullptr, &m_buffer);
        if(res){
        
        abort();
        }
        VkMemoryRequirements memRequirements{};
        vkGetBufferMemoryRequirements(device, m_buffer, &memRequirements);

        VkMemoryAllocateInfo alloc_info = {};
        alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc_info.pNext = NULL;
        alloc_info.memoryTypeIndex = 0;

        alloc_info.allocationSize = memRequirements.size;

        bool pass = VKRenderBackEnd::shared()->memory_type_from_properties(memRequirements.memoryTypeBits,
                                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                           &alloc_info.memoryTypeIndex);
        if (!pass)
        {
            fprintf(stderr, "No host-visible coherent memory for device buffer\n");
            abort();
        }
 
        res = vkAllocateMemory(device, &alloc_info, NULL,
                               &(m_memory));
        //printf("allocate Memory %zd\n", m_bufferSize);
        if(res){
        
        abort();
        }
        res = vkBindBufferMemory(device, m_buffer, m_memory, 0);
        if(res){
        
        abort();
        }
    }
    void DeviceBufferVK::allocateEmptyPoolImp(size_t ammount)
    {
        VkResult res = VK_SUCCESS;
        auto device = VKRenderBackEnd::shared()->getDevice();
        if(m_buffer != VK_NULL_HANDLE && m_memory != VK_NULL_HANDLE && (ammount <= m_bufferSize))
        {
            return;
        }
        auto memoryPool = VKRenderBackEnd::shared()->getMemoryPool();
        if (m_buffer != VK_NULL_HANDLE)
        {
            memoryPool->destroyBuffer(m_buffer, m_bufferInfo);
        }
        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        if(m_alignment > 0)
        {
            bufferInfo.size = ((ammount - 1) / m_alignment + 1) * m_alignment;
        }
        else
        {
            bufferInfo.size = ammount;
        }
        
        if(m_type == DeviceBufferType::Vertex){
            bufferInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        
        }
        else if(m_type == DeviceBufferType::Index){
            bufferInfo.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        }
        else if(m_type == DeviceBufferType::Uniform){
            bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        }
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        auto info = memoryPool->createBuffer(bufferInfo, &m_buffer);
        m_memory = info.getMemory();
        m_bufferSize = bufferInfo.size;//info.getSize();
        m_offset = info.getOffset();
        m_bufferInfo = info;
    }
	bool DeviceBufferVK::init(DeviceBufferType type)
	{
        m_type = type;
		return false;
	}
	void DeviceBufferVK::bind()
	{
	}
    bool DeviceBufferVK::hasEnoughRoom(size_t size)
    {
        return (getBuffer() != VK_NULL_HANDLE && this->getSize() > size);
    }
    bool DeviceBufferVK::isValid()
    {
        return getBuffer() != VK_NULL_HANDLE;
    }
    VkBuffer DeviceBufferVK::getBuffer()
    {
        return m_buffer;
    }
    size_t DeviceBufferVK::getSize()
    {
        return m_bufferSize;
    }
    size_t DeviceBufferVK::getOffset()
    {
        return m_offset;
    }
    VkDeviceMemory DeviceBufferVK::getMemory()
    {
        return m_memory;
    }

    void DeviceBufferVK::setUsePool(bool isUsed)
    {
        m_isUsePool = isUsed;
    }

    void DeviceBufferVK::map(size_t offset, size_t size)
    {
        VKRenderBackEnd::shared()->waitForFrameResources();
        if (m_tmpData || offset >= m_bufferSize || size > m_bufferSize - offset)
        {
            fprintf(stderr, "Invalid buffer mapping: offset %zu size %zu capacity %zu\n", offset, size, m_bufferSize);
            abort();
        }
        m_mappedSize = size ? size : m_bufferSize - offset;
        if (!m_isUsePool)
        {
            // Capture tools record the mapped range on unmap, even if only one item changed.
            auto device = VKRenderBackEnd::shared()->getDevice();
            VK_CHECK_RESULT(vkMapMemory(device, m_memory, m_offset + offset, m_mappedSize, 0, &m_tmpData));
        }
        else
        {
            // VMA already returns a pointer relative to the suballocation.
            VKRenderBackEnd::shared()->getMemoryPool()->map(m_bufferInfo, &m_tmpData);
            m_tmpData = static_cast<char*>(m_tmpData) + offset;
        }
    }

    void DeviceBufferVK::unmap()
    {
        auto device = VKRenderBackEnd::shared()->getDevice();
        if(!m_isUsePool)
        {
            vkUnmapMemory(device, m_memory);
        }
        else
        {
            auto memoryPool = VKRenderBackEnd::shared()->getMemoryPool();
            memoryPool->unmap(m_bufferInfo);
        }
        m_tmpData = nullptr;
        m_mappedSize = 0;
    }

    void DeviceBufferVK::copyFrom(void* ptr, size_t size, size_t memOffset)
    {
        if (!m_tmpData || memOffset > m_mappedSize || size > m_mappedSize - memOffset)
        {
            fprintf(stderr, "Buffer write outside mapped range: offset %zu size %zu mapped %zu\n", memOffset, size, m_mappedSize);
            abort();
        }
        memcpy(static_cast<char*>(m_tmpData) + memOffset, ptr, size);
    }

    bool DeviceBufferVK::copyTo(void* destination, size_t size)
    {
        if (m_type != DeviceBufferType::Readback || !destination || !size || size > m_bufferSize) return false;
        map(0, size);
        memcpy(destination, m_tmpData, size);
        unmap();
        return true;
    }
 
}
