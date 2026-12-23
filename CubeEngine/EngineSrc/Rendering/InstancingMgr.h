#pragma once

#include "DrawableRenderProxy.h"
#include <map>
#include <tuple>

namespace tzw
{
class InstancedMesh;

// Each view owns its batches and upload buffers until frame playback is complete.
class InstancingMgr
{
public:
    struct Batch
    {
        DrawableRenderProxy::Section section;
        DrawPassTypeMask drawPassMask;
        std::vector<InstanceData> instances;
    };

    InstancingMgr();
    ~InstancingMgr();
    void prepare();
    void pushInstanceRenderData(const DrawableRenderProxy::Section& section, DrawPassTypeMask mask,
        const InstanceData& instance);
    void pushInstanceRenderData(const DrawableRenderProxy::Section& section, DrawPassTypeMask mask,
        const InstanceData* instances, size_t count);
    const std::vector<Batch>& batches() const { return m_batches; }
    InstancedMesh* submitInstanced(Mesh* mesh, const std::vector<InstanceData>& instances);

private:
    std::map<std::tuple<DrawPassTypeMask, MaterialBinding*, Mesh*>, size_t> m_batchIndices;
    std::vector<Batch> m_batches;
    std::vector<std::unique_ptr<InstancedMesh>> m_meshList;
    size_t m_used = 0;
};
}
