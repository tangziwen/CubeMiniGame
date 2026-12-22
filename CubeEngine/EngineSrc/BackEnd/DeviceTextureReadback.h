#pragma once

#include "DeviceBuffer.h"
#include "DeviceTexture.h"
#include <memory>

namespace tzw
{
// Keep the destination alive through the frame fence. Access on the render thread
// or after flushing it. Rows are tightly packed in the source's native format.
class DeviceTextureReadback
{
public:
    static bool supports(const DeviceTexture& source);
    bool isReady() const { return m_ready; }
    const ImageMetaInfo& info() const { return m_info; }
    size_t byteSize() const { return m_bytes; }
    bool copyTo(void* destination, size_t capacity) const;
    void discard() { m_ready = false; }

private:
    friend class DeviceCommandList;
    bool prepare(const DeviceTexture& source);
    std::unique_ptr<DeviceBuffer> m_buffer;
    ImageMetaInfo m_info{};
    size_t m_bytes = 0;
    bool m_ready = false;
};
}
