#pragma once

#include "InstancingMgr.h"
#include "RenderCommand.h"
#include <vector>

namespace tzw
{
class RenderQueue
{
    friend class RenderScene;
    friend class OutlinePass;
public:
    const std::vector<RenderCommand>& getList() const { return m_fullList; }
    void clearCommands();
    void dispatch(RenderQueue* queue, DrawPassTypeMask drawPassMask, MaterialBinding* material = nullptr) const;

private:
    void addRenderCommand(const RenderCommand& command);
    std::vector<RenderCommand> m_fullList;
    InstancingMgr m_instancesBatcher;
};
}
