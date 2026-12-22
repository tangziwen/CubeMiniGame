#include "GamePartRenderNode.h"
#include "Rendering/DrawableRenderProxy.h"


#include "GamePart.h"
#include "3D/Model/Model.h"
#include "3D/Primitive/CubePrimitive.h"

namespace tzw
{
	GamePartRenderNode::GamePartRenderNode(GameItem * item, GamePart * partInstance)
	{
		m_isHovering = false;
		m_state = "default";
		m_isNeedUpdateRenderInfo = true;
		m_item = item;
		m_partParent = partInstance;
		m_visualInfo = m_item->m_visualInfo;
		m_partSurface = partInstance->getPartSurface();
		setRenderMode(RenderMode::COMMON);
		
		setCastShadow(true);
		auto size = m_visualInfo.size;
		//auto cube = new CubePrimitive(size.x, size.y, size.z, false);
		//m_localAABB = cube->getMesh()->getAabb();
		m_localAABB = GamePartRenderMgr::shared()->getPartLocalAABB(m_visualInfo);
	}

	void GamePartRenderNode::setColor(vec4 newColor)
	{
		m_color = newColor;
	}

    void GamePartRenderNode::syncRenderProxy(DrawableFrame& frame)
    {
        if (!getIsVisible()) return;
        auto& state = captureProxyState(frame);
        state.instancing = m_renderMode == RenderMode::COMMON;
        if (state.instancing)
            state.tint = m_isHovering ? vec4(0.9f, 0.8f, 0.1f, 1.0f) : m_color;
        else
            state.tint = vec4(1, 1, 1, 1);
        if (m_renderMode == RenderMode::AFTER_DEPTH)
        {
            state.drawPassMask = DrawPassType::AfterDepthClear;
            state.castShadow = false;
        }

        if (!m_infoList.empty() && !m_isNeedUpdateRenderInfo) return;
        m_infoList.clear();
        GamePartRenderMgr::shared()->getRenderInfo(state.instancing, this, m_visualInfo, m_partSurface, m_infoList);
        auto& update = frame.updates.emplace_back();
        update.proxy = m_drawableProxy;
        for (const auto& info : m_infoList)
            update.sections.push_back({info.mesh, info.material, info.material->weak_from_this().lock(), nullptr});
        m_isNeedUpdateRenderInfo = false;
    }

	VisualInfo* GamePartRenderNode::getVisualInfo()
	{
		return &m_visualInfo;
	}

	PartSurface* GamePartRenderNode::getPartSurface() const
	{
		return m_partSurface;
	}

	void GamePartRenderNode::setPartSurface(PartSurface* const partSurface)
	{
		m_partSurface = partSurface;
		m_isNeedUpdateRenderInfo = true;
	}
	GamePartRenderNode::RenderMode GamePartRenderNode::getRenderMode()
	{
		return m_renderMode;
	}
	void GamePartRenderNode::setRenderMode(RenderMode mode)
	{
		m_renderMode = mode;
		updateRenderMode();
		m_isNeedUpdateRenderInfo = true;
	}
	void GamePartRenderNode::setSpecifiedMat(MaterialInstance* mat)
	{
		m_specifiedMat = mat;
        m_isNeedUpdateRenderInfo = true;
	}
	MaterialInstance* GamePartRenderNode::getSpecifiedMat()
	{
		return m_specifiedMat;
	}
	GamePart* GamePartRenderNode::getPartParent()
	{
		return m_partParent;
	}
	void GamePartRenderNode::forceUpdate()
	{
		m_isNeedUpdateRenderInfo = true;
	}
	std::string GamePartRenderNode::getState()
	{
		return m_state;
	}
	void GamePartRenderNode::setState(std::string newState)
	{
		m_state = newState;
        m_isNeedUpdateRenderInfo = true;
	}
	bool GamePartRenderNode::getIsHovering()
	{
		return m_isHovering;
	}
	void GamePartRenderNode::setIsHovering(bool hovering)
	{
		m_isHovering = hovering;
	}
	void GamePartRenderNode::updateRenderMode()
	{
		switch(m_renderMode)
		{
		case RenderMode::COMMON:
			setDrawableFlag(static_cast<uint32_t>(DrawableFlag::Instancing));
			break;
		case RenderMode::NO_INSTANCING:
			setDrawableFlag(static_cast<uint32_t>(DrawableFlag::Drawable));
			break;
		case RenderMode::AFTER_DEPTH:
			setDrawableFlag(static_cast<uint32_t>(DrawableFlag::Drawable));
			break;
		}
	}
}
