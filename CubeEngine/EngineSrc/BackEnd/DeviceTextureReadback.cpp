#include "DeviceTextureReadback.h"

#include "Engine/Engine.h"
#include "RenderBackEndBase.h"

namespace tzw
{
bool DeviceTextureReadback::supports(const DeviceTexture& source)
{
    const auto& info = source.m_metaInfo;
    return source.getTextureRole() == TextureRoleEnum::AS_COLOR &&
        source.getTextureUsage() != TextureUsageEnum::SAMPLE_ONLY && info.width > 0 && info.height > 0 &&
        info.depth == 1 && ImageFormatGetSize(info.m_imageFormat) != 0 && !ImageFormatIsDepth(info.m_imageFormat);
}

bool DeviceTextureReadback::prepare(const DeviceTexture& source)
{
    m_ready = false;
    if (!supports(source)) return false;
    if (!m_buffer)
    {
        m_buffer.reset(Engine::shared()->getRenderBackEnd()->createBuffer_imp());
        if (!m_buffer) return false;
        m_buffer->init(DeviceBufferType::Readback);
    }
    m_info = source.m_metaInfo;
    m_bytes = size_t(m_info.width) * m_info.height * ImageFormatGetSize(m_info.m_imageFormat);
    if (m_buffer->getSize() < m_bytes) m_buffer->allocateEmpty(m_bytes);
    return m_buffer->isValid() && m_buffer->getSize() >= m_bytes;
}

bool DeviceTextureReadback::copyTo(void* destination, size_t capacity) const
{
    return m_ready && destination && capacity >= m_bytes && m_buffer->copyTo(destination, m_bytes);
}
}
