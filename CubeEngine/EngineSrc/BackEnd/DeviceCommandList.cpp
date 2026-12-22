#include "DeviceCommandList.h"
#include "DeviceTextureReadback.h"
#include <algorithm>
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
    m_readbacks.clear();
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

bool DeviceCommandList::readbackTexture(DeviceTexture* source, DeviceTextureReadback& destination)
{
    if (m_ready || !source || std::find(m_readbacks.begin(), m_readbacks.end(), &destination) != m_readbacks.end() ||
        !destination.prepare(*source)) return false;
    append(ReadbackTexture{source, destination.m_buffer.get()});
    m_readbacks.push_back(&destination);
    return true;
}

void DeviceCommandList::completeReadbacks() const
{
    for (auto* readback : m_readbacks) readback->m_ready = true;
}

size_t DeviceCommandList::drawCallCount(const char* passName) const
{
    size_t count = 0;
    bool matches = !passName;
    for (const auto& command : m_commands)
    {
        if (const auto* pass = std::get_if<BeginPass>(&command))
            matches = !passName || pass->name == passName;
        else if (std::holds_alternative<EndPass>(command))
            matches = !passName;
        else if (matches && std::holds_alternative<DrawIndexed>(command))
            ++count;
    }
    return count;
}
}
