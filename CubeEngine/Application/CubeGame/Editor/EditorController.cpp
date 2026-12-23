#include "EditorController.h"
#include "BulldozerTarget.h"
#include "BuilderPicking.h"
#include "2D/NotificationSystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/Rail/RailSystem.h"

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

void EditorController::browse(BuilderPage page)
{
	if (m_state.inGroup() && (page == BuilderPage::Terrain || page == BuilderPage::Vegetation ||
		page == BuilderPage::Rail))
		return;
	m_page = m_page == page ? BuilderPage::None : page;
	if (!m_state.canInspect())
		clearTool();
}

SceneryCategory EditorController::category() const
{
	if (m_state.inGroup() && m_category == SceneryCategory::Prefab)
		return SceneryCategory::Basic;
	return m_category;
}

void EditorController::browseCategory(SceneryCategory next)
{
	if (m_page != BuilderPage::Build || (m_state.inGroup() && next == SceneryCategory::Prefab))
		return;
	if (next != category() && !m_state.canInspect())
		clearTool();
	m_category = next;
}

bool EditorController::cancelPreview(bool visible)
{
	if (m_scenery.gizmo.dragging())
	{
		m_scenery.gizmo.cancel();
		return true;
	}
	const auto& rail = m_state.rail;
	const bool railPlacement = m_state.isRailActive() &&
		((rail.domain == RailEditDomain::Track && rail.trackAction == RailTrackAction::AddTrack) ||
		 (rail.domain == RailEditDomain::Point && (rail.pointAction == RailPointAction::AddStation ||
		                                          rail.pointAction == RailPointAction::AddRoutePoint)));
	const bool previewTool = m_state.isPlacing() || m_state.isMoving() || m_state.isCopying() ||
		m_state.isTerrainActive() || m_state.mode() == EditorMode::PlaceVegetation;
	if (m_state.mode() != EditorMode::AssignToGroup && m_state.mode() != EditorMode::StationIncludeTrack && !railPlacement && !(visible && previewTool))
		return false;
	clearTool();
	return true;
}

void EditorController::closeTools()
{
	m_page = BuilderPage::None;
	clearTool();
}

void EditorController::beginTool()
{
	clearTool();
	m_scenery.selected = 0;
}

void EditorController::toggleBulldozer()
{
	const bool activate = !m_state.isRemoving();
	closeTools();
	m_scenery.selected = 0;
	if (activate)
		m_state.setMode(m_state.inGroup() ? EditorMode::GroupRemovePart : EditorMode::Bulldozer);
}

bool EditorController::sampleScenery(const ScenerySystem& system, int leaf)
{
	if ((!m_state.isSampling() && !m_state.canInspect()) || !system.resolveTarget(leaf, m_state.groupId()))
		return false;
	const auto* node = system.find(leaf);
	const auto* def = system.findDefinition(node->definition);
	const auto* group = system.find(m_state.groupId());
	if (!def || (group && def->trackKit && !group->station))
		return false;

	beginTool();
	m_page = BuilderPage::Build;
	m_category = def->category;
	m_scenery.choose(m_state, node->definition);
	m_scenery.material = node->material;
	m_scenery.tint = node->tint;
	m_scenery.yaw = system.worldPose(leaf).yaw - system.worldPose(m_state.groupId()).yaw;
	return true;
}

void EditorController::inspectHit(const BuilderPicking::WorldHit& hit, const ScenerySystem* system)
{
	if (!m_state.canInspect() || !system)
		return;
	const bool inGroup = m_state.inGroup();
	if (inGroup && (hit.railObject.isValid() || hit.plant.index >= 0 || hit.part))
		return;
	m_scenery.inspect(m_state, *system, hit.scenery);
	if (!inGroup && m_state.inGroup())
		m_page = BuilderPage::None;
}

void EditorController::clearTool()
{
	m_state.clear();
	m_previewAtCursor = false;
	m_scenery.cancel();
	m_terrainController.endStroke();
	m_vegetation.endStroke();
}

void EditorController::onFrameUpdate(float delta)
{
	const bool editing = !hidden && GameState::shared()->getPlayerMode() == PlayerMode::Builder &&
		!GameUISystem::shared()->isNeedShowWindow() && GameWorld::shared()->getCurrentState() == GAME_STATE_RUNNING;
	m_scenery.updatePreview(m_state, editing);
	m_vegetation.updatePreview(editing ? m_state : EditorState());
	if (editing)
	{
		m_terrainController.updateBrush(m_state, delta);
		m_railController.syncWorldVisuals(m_state);
		// A held camera button temporarily hides placement previews. Keep the pre-click result.
		if (!Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_RIGHT))
			m_previewAtCursor = m_scenery.preview.valid || m_terrainController.previewVisible() ||
				m_vegetation.previewVisible();
		return;
	}

	m_previewAtCursor = false;
	m_terrainController.updateBrush(EditorState(), delta);
	if (GameState::shared()->getPlayerMode() == PlayerMode::Builder)
		m_railController.hideWorldVisuals();
}

bool EditorController::onMousePress(int button, vec2 cursor, InspectPanel& inspectPanel)
{
	if (hidden || GameState::shared()->getPlayerMode() != PlayerMode::Builder || GameUISystem::shared()->isNeedShowWindow()
		|| GameWorld::shared()->getCurrentState() != GAME_STATE_RUNNING)
	{
		return false;
	}
	if (button == TZW_MOUSE_BUTTON_LEFT)
	{
		if (EventMgr::shared()->isMouseButtonConsumed(TZW_MOUSE_BUTTON_LEFT) || !BuilderPicking::acceptsWorldPointer(cursor))
		{
			return false;
		}
		if (m_state.canInspect())
		{
			if (m_scenery.selected && m_scenery.beginGizmo(m_state, cursor))
				return true;
			const auto hit = BuilderPicking::pickWorld(cursor);
			inspectHit(hit, GameWorld::shared()->scenery());
			if (!m_state.inGroup())
				inspectPanel.inspect(hit);
			return true;
		}
		if (m_state.isRemoving())
		{
			const auto target = BulldozerTarget::pick(cursor, m_state.groupId());
			// Consume an out-of-scope hit without falling through to other world tools.
			if (m_state.inGroup())
			{
				if (target.scenery)
					m_scenery.removeMember(m_state, *GameWorld::shared()->scenery(), target.scenery, false);
				return true;
			}
			if (!target.demolish())
				NotificationSystem::shared()->push(u8"这里没有可拆除的物件", NotificationLevel::Warning);
			return true;
		}
        if (m_state.rail.lineAction == RailLineAction::AddControlPoint)
        {
            const auto hit = BuilderPicking::pickWorld(cursor);
            auto* system = GameWorld::shared()->scenery();
            auto* rail = GameWorld::shared()->railSystem();
            if (system && rail && hit.scenery)
            {
                const int id = system->resolveTarget(hit.scenery,0);
                if (const auto* station = rail->stationManager().forGroup(id))
                {
                    m_railController.addStationToSelectedLine(station->id);
                    return true;
                }
            }
        }
        if (m_state.mode() == EditorMode::StationIncludeTrack)
        {
            const auto target = BuilderPicking::pickWorld(cursor).railObject;
            auto* rail = GameWorld::shared()->railSystem();
            if (target.kind != RailInspectTargetKind::Track || !rail || !rail->includeTrack(m_state.groupId(),target.segmentId))
                NotificationSystem::shared()->push(u8"请点击尚未归属车站的轨道段",NotificationLevel::Warning);
            return true;
        }
		if (m_state.isSampling())
		{
			if (auto* system = GameWorld::shared()->scenery())
				sampleScenery(*system, BuilderPicking::pickWorld(cursor).scenery);
			return true;
		}
		if (m_scenery.click(m_state, cursor))
			return true;
		if (m_vegetation.handlePrimaryClick(m_state, cursor))
			return true;
		if (m_terrainController.handlePrimaryClick(m_state, cursor))
		{
			return true;
		}
		return m_railController.handlePrimaryClick(m_state);
	}
	return false;
}

} // namespace tzw
