#include "DeviceCommandList.h"
#include <stdexcept>
#include <utility>

namespace tzw
{
DeviceCommandList::DeviceCommandList()
    : DeviceRenderCommand(nullptr)
{
}

void DeviceCommandList::startRecord()
{
    m_commands.clear();
    m_drawCounts.clear();
    m_descriptors.clear();
    m_ready = false;
}

size_t DeviceCommandList::nextDrawIndex(DevicePipeline* pipeline)
{
    if (m_ready) throw std::logic_error("Cannot allocate a draw slot in a finished DeviceCommandList");
    return m_drawCounts[pipeline]++;
}

void DeviceCommandList::endRecord()
{
    m_ready = true;
}

void DeviceCommandList::append(Command command)
{
    if (m_ready) throw std::logic_error("Cannot append to a finished DeviceCommandList");
    m_commands.emplace_back(std::move(command));
}

void DeviceCommandList::bindDescriptors(DevicePipeline* pipeline, DeviceDescriptor* const* descriptors,
    uint32_t count, bool compute)
{
    if (!count) return;
    append(BindDescriptors{pipeline, m_descriptors.size(), count, compute});
    m_descriptors.insert(m_descriptors.end(), descriptors, descriptors + count);
}

bool DeviceCommandList::textureBarrier(const DeviceTextureBarrier& barrier)
{
    if (!barrier.texture || !barrier.levelCount || barrier.after.layout == DeviceTextureLayout::Undefined)
        return false;
    append(barrier);
    return true;
}

bool DeviceCommandList::blitTexture(const DeviceTextureBlit& blit)
{
    if (!blit.source || !blit.destination || blit.size.x <= 0 || blit.size.y <= 0) return false;
    append(blit);
    return true;
}
}
