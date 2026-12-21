#pragma once
#include "Engine/EngineDef.h"
#include <functional>
#include <unordered_set>
#include <unordered_map>
#include "Rendering/RenderCommand.h"

namespace tzw {
    struct DrawableFrame;
    struct DrawableFrameData;
	class InstancingMgr;
	class RenderQueue
	{
	public:
		RenderQueue();
        void setDrawableFrame(DrawableFrame* frame) { m_drawableFrame = frame; }
        DrawableFrame* drawableFrame() const { return m_drawableFrame; }
        void addProxyDraw(const DrawableFrameData& data, DrawPassTypeMask requestedMask);
        void resolveProxyDraws(const Matrix44& view, const Matrix44& projection, MaterialBinding* overrideMaterial = nullptr);
		void addRenderCommand(RenderCommand& command, int level);
		void addInstancedData(InstanceRendereData & data, DrawPassTypeMask drawPassMask = DrawPassType::GBuffer, int batchID = 0);
		std::vector<RenderCommand> & getList();
		const std::vector<RenderCommand> & getList() const;
		void clearCommands();
		void dispatch(RenderQueue * queue, DrawPassTypeMask drawPassMask);
		void generateInstancedDrawCall(DrawPassTypeMask drawPassMask = DrawPassType::GBuffer, int batchID = 0, int requirementArg = 0);
	private:
        struct ProxyDraw
        {
            size_t position;
            const DrawableFrameData* data;
            DrawPassTypeMask requestedMask;
        };
        DrawableFrame* m_drawableFrame = nullptr;
        std::vector<ProxyDraw> m_proxyDraws;
        std::vector<RenderCommand> m_merged;
		std::vector<RenderCommand> m_fullList;
		InstancingMgr * m_instancesBatcher;
	};

} // namespace tzw
