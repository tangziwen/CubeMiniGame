#pragma once
#include "DeviceResource.h"
#include <cstddef>


namespace tzw
{
enum class DeviceBufferType{
	Vertex,
	Index,
	Uniform,
    Readback
};
class DeviceBuffer : public DeviceResource
{
public:
	DeviceBuffer();
	virtual ~DeviceBuffer() = default;
	virtual void allocate(void * data, size_t ammount) = 0;
	virtual void allocateAndSet(size_t alloc_size, void * data, size_t ammount);
	virtual void allocateEmpty(size_t ammount);
	virtual bool init(DeviceBufferType type) = 0;
	unsigned int m_uid;//temporally for opengl
	virtual void bind() = 0;//only for GL
	virtual void setUsePool(bool isUsed) = 0;//only for vulkan
	void setAlignment(size_t newAlignment);
	size_t getAlignment();
	virtual size_t getSize();
	DeviceBufferType m_type {DeviceBufferType::Vertex};
	virtual bool hasEnoughRoom(size_t size);
	virtual bool isValid();
	// copyFrom offsets are relative to the mapped range. A zero size maps the remainder.
    virtual void map(size_t offset = 0, size_t size = 0);
	virtual void unmap();
	virtual void copyFrom( void * ptr, size_t size, size_t memOffset = 0);
    // Readback buffers are host-readable after the submission fence.
    virtual bool copyTo(void* destination, size_t size) { return false; }
protected:
	size_t m_alignment = 0;
};

// Borrows a range from its buffer owner; mapping does not transfer ownership.
struct DeviceItemBuffer
{
    DeviceBuffer* m_buffer = nullptr;
    size_t m_offset = 0;
    size_t m_size = 0;
    void map();
    void copyFrom(const void* ptr, size_t size, size_t memOffset = 0);
    void unMap();
};
};

