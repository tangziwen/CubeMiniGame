#include "RenderQueues.h"
#include "DrawableProxy.h"
#include "Technique/Material.h"
#include <utility>
#include "3D/Vegetation/FoliageSystem.h"
#include "Rendering/InstancingMgr.h"
#include "../3D/ShadowMap/ShadowMap.h"
namespace tzw
{
	RenderQueue::RenderQueue()
	{
		m_instancesBatcher = new InstancingMgr();
	}

    void RenderQueue::addProxyDraw(const DrawableFrameData& data, DrawPassTypeMask requestedMask)
    {
        m_proxyDraws.push_back({m_fullList.size(), &data, requestedMask});
    }

    void RenderQueue::resolveProxyDraws(const Matrix44& view, const Matrix44& projection, MaterialBinding* overrideMaterial)
    {
        if (m_proxyDraws.empty()) return;

        // Keep the original traversal order, including transparent draws and
        // consecutive proxy submissions between two ordinary commands.
        size_t next = 0;
        m_merged.reserve(m_fullList.size() + m_proxyDraws.size());
        for (const ProxyDraw& draw : m_proxyDraws)
        {
            while (next < draw.position) m_merged.emplace_back(std::move(m_fullList[next++]));
            const DrawableFrameData& data = *draw.data;
            for (const DrawableProxy::Section& section : data.proxy->sections)
            {
                const DrawPassTypeMask mask = g_ResolveDrawPass(data.drawPassMask,
                    section.material->getMaterial()->getDrawPassType(), data.castShadow, draw.requestedMask);
                if (mask == DrawPassType::Unset) continue;
                MaterialBinding* material = overrideMaterial ? overrideMaterial : section.material;
                m_merged.emplace_back(section.mesh, material, nullptr, mask);
                RenderCommand& command = m_merged.back();
                command.setRenderItemKey(data.proxy.get());
                command.m_transInfo.m_worldMatrix = data.world;
                command.m_transInfo.m_viewMatrix = view;
                command.m_transInfo.m_projectMatrix = projection;
                command.m_transInfo.tint = data.tint;
                command.setOutlineEnabled(data.outlineEnabled);
                command.setOutlineColor(data.outlineColor);
            }
        }
        while (next < m_fullList.size()) m_merged.emplace_back(std::move(m_fullList[next++]));
        m_fullList.swap(m_merged);
        m_merged.clear();
        m_proxyDraws.clear();
    }

	void RenderQueue::addRenderCommand(RenderCommand& command, int level)
	{
		m_fullList.emplace_back(command);
	}

	void RenderQueue::addInstancedData(InstanceRendereData& data, DrawPassTypeMask drawPassMask, int batchID)
	{
		m_instancesBatcher->pushInstanceRenderData(drawPassMask, data, batchID);
	}

	std::vector<RenderCommand>& RenderQueue::getList()
	{
		return m_fullList;
	}

	const std::vector<RenderCommand>& RenderQueue::getList() const
	{
		return m_fullList;
	}

	void RenderQueue::clearCommands()
	{
		m_fullList.clear();
        m_proxyDraws.clear();
		m_instancesBatcher->prepare(DrawPassType::All, -1);
	}

	void RenderQueue::dispatch(RenderQueue* otherQueue, DrawPassTypeMask drawPassMask)
	{
		otherQueue->clearCommands();
		for(auto& cmd :m_fullList)
		{
			if(cmd.getDrawPassMask() & drawPassMask)
			{
				otherQueue->addRenderCommand(cmd, 0);
			}
		}
	}

	void RenderQueue::generateInstancedDrawCall(DrawPassTypeMask drawPassMask, int batchID, int requirementArg)
	{
		m_instancesBatcher->generateDrawCall(drawPassMask, this, batchID, requirementArg);
	}
}
