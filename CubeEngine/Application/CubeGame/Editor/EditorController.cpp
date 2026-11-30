#include "EditorController.h"
#include "BulldozerTarget.h"
#include "2D/NotificationSystem.h"
#include "CubeGame/GameWorld.h"

#include "CubeGame/GameState.h"
#include "CubeGame/UI/InspectPanel.h"
#include "Event/Event.h"
#include "Event/EventMgr.h"

namespace tzw {

EditorState& EditorController::state()
{
	return m_state;
}

const EditorState& EditorController::state() const
{
	return m_state;
}

TerrainEditingController& EditorController::terrain()
{
	return m_terrainController;
}

RailEditingController& EditorController::rail()
{
	return m_railController;
}

VegetationEditingController& EditorController::vegetation()
{
	return m_vegetation;
}

void EditorController::switchToTab(int tabIndex, EditorModuleId moduleId)
{
	if (m_activeTab == tabIndex)
	{
		return;
	}

	if (m_state.module != moduleId && m_state.module != EditorModuleId::Bulldozer)
	{
		m_state.clear();
	}
	m_activeTab = tabIndex;
}

void EditorController::onFrameUpdate(float delta)
{
	const bool editing = GameState::shared()->getPlayerMode() == PlayerMode::Builder && !GameUISystem::shared()->isNeedShowWindow();
	m_vegetation.updatePreview(editing ? m_state : EditorState());
	if (editing)
	{
		m_terrainController.updateBrush(m_state, delta);
		m_railController.syncWorldVisuals(m_state);
		return;
	}

	m_terrainController.updateBrush(EditorState(), delta);
	if (GameState::shared()->getPlayerMode() == PlayerMode::Builder)
		m_railController.hideWorldVisuals();
}

bool EditorController::onMousePress(int button, vec2 cursor, InspectPanel& inspectPanel)
{
	if (GameState::shared()->getPlayerMode() != PlayerMode::Builder || GameUISystem::shared()->isNeedShowWindow()
		|| GameWorld::shared()->getCurrentState() != GAME_STATE_RUNNING)
	{
		return false;
	}
	if (button == TZW_MOUSE_BUTTON_LEFT)
	{
		if (EventMgr::shared()->isMouseButtonConsumed(TZW_MOUSE_BUTTON_LEFT))
		{
			return false;
		}
		if (m_state.module == EditorModuleId::Bulldozer)
		{
			if (!BulldozerTarget::pick(cursor).demolish())
				NotificationSystem::shared()->push(u8"这里没有可拆除的物件", NotificationLevel::Warning);
			return true;
		}
		if (m_vegetation.handlePrimaryClick(m_state, cursor))
			return true;
		if (m_terrainController.handlePrimaryClick(m_state, cursor))
		{
			return true;
		}
		return m_railController.handlePrimaryClick(m_state, inspectPanel);
	}
	return false;
}

} // namespace tzw
