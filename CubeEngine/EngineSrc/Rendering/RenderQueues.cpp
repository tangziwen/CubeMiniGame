#include "RenderQueues.h"

namespace tzw
{
void RenderQueue::addRenderCommand(const RenderCommand& command)
{
    m_fullList.push_back(command);
}

void RenderQueue::clearCommands()
{
    m_fullList.clear();
    m_instancesBatcher.prepare();
}

void RenderQueue::dispatch(RenderQueue* otherQueue, DrawPassTypeMask drawPassMask, MaterialBinding* material) const
{
    otherQueue->clearCommands();
    for (const auto& command : m_fullList)
    {
        if (!command.hasDrawPass(drawPassMask)) continue;
        otherQueue->addRenderCommand(command);
        if (material)
        {
            auto& draw = otherQueue->m_fullList.back();
            draw.setMat(material);
            draw.setDrawPassMask(drawPassMask);
        }
    }
}
}
