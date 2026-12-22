#pragma once
#include "Engine/EngineDef.h"
#include <functional>
#include <unordered_set>
#include <unordered_map>
#include "Rendering/RenderCommand.h"

namespace tzw {
    class RenderScene;
	class InstancingMgr;
	class RenderQueue
	{
	public:
		RenderQueue();
        void markLegacyDraws(size_t precedingProxies);
		void addRenderCommand(RenderCommand& command, int level);
		void addInstancedData(InstanceRendereData & data, DrawPassTypeMask drawPassMask = DrawPassType::GBuffer, int batchID = 0);
		std::vector<RenderCommand> & getList();
		const std::vector<RenderCommand> & getList() const;
		void clearCommands();
		void dispatch(RenderQueue * queue, DrawPassTypeMask drawPassMask);
		void generateInstancedDrawCall(DrawPassTypeMask drawPassMask = DrawPassType::GBuffer, int batchID = 0, int requirementArg = 0);
	private:
        friend class RenderScene;
        // Number of preceding scene proxies for each legacy command. Instanced
        // and debug commands at the end of the queue need no marker.
        std::vector<size_t> m_precedingProxies;
        std::vector<RenderCommand> m_merged;
		std::vector<RenderCommand> m_fullList;
		InstancingMgr * m_instancesBatcher;
	};

} // namespace tzw
