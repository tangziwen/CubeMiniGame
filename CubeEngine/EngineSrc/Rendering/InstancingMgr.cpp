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
    const auto key = std::make_tuple(mask, section.materialProxy.get(), section.mesh);
    const auto result = m_batchIndices.emplace(key, m_batches.size());
    if (result.second)
        m_batches.push_back({section, mask, {}});
    m_batches[result.first->second].instances.push_back(instance);
}

InstancedMesh* InstancingMgr::submitInstanced(Mesh* mesh, const std::vector<InstanceData>& instances)
{
    if (m_used == m_meshList.size())
        m_meshList.push_back(std::make_unique<InstancedMesh>(mesh));
    InstancedMesh* instanced = m_meshList[m_used++].get();
    instanced->setMesh(mesh);
    instanced->pushInstances(instances);
    instanced->submitInstanced();
    return instanced;
}
}
