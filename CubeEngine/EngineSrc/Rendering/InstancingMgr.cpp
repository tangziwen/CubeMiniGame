#include "InstancingMgr.h"
#include "Mesh/InstancedMesh.h"
#include "Technique/Material.h"

namespace tzw
{
InstancingMgr::InstancingMgr() = default;
InstancingMgr::~InstancingMgr() = default;

void InstancingMgr::prepare()
{
    m_used = 0;
    m_batchIndices.clear();
    m_batches.clear();
}

void InstancingMgr::pushInstanceRenderData(const DrawableRenderProxy::Section& section,
    DrawPassTypeMask mask, const InstanceData& instance)
{
    pushInstanceRenderData(section, mask, &instance, 1);
}

void InstancingMgr::pushInstanceRenderData(const DrawableRenderProxy::Section& section,
    DrawPassTypeMask mask, const InstanceData* instances, size_t count)
{
    const auto key = std::make_tuple(mask, section.materialProxy.get(), section.mesh);
    const auto result = m_batchIndices.try_emplace(key, m_batches.size());
    if (result.second)
        m_batches.push_back({section, mask, {}});
    auto& batch = m_batches[result.first->second].instances;
    if (count == 1) batch.push_back(*instances);
    else batch.insert(batch.end(), instances, instances + count);
}

InstancedMesh* InstancingMgr::submitInstanced(Mesh* mesh, const std::vector<InstanceData>& instances)
{
    if (m_used == m_meshList.size())
        m_meshList.push_back(std::make_unique<InstancedMesh>(mesh));
    InstancedMesh* instanced = m_meshList[m_used++].get();
    instanced->setMesh(mesh);
    instanced->submitInstanced(instances);
    return instanced;
}
}
