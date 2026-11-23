#include "TerrainEditingController.h"

#include "TerrainBrushPreview.h"
#include "2D/IMGUISystem.h"
#include "2D/imgui_internal.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "AudioSystem/AudioSystem.h"
#include "Scene/ScenePickingSystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/GameState.h"

#include <algorithm>
#include <cmath>

namespace tzw {

namespace
{
constexpr float StampInterval = 0.10f;

bool overInterface(vec2 cursor)
{
	const ImGuiIO& io = ImGui::GetIO();
	if (io.WantCaptureMouse || cursor.x < 0 || cursor.y < 0 || cursor.x >= io.DisplaySize.x || cursor.y >= io.DisplaySize.y)
	{
		return true;
	}
	// ImGui clears HoveredWindow while a drag that started in the world is held.
	for (const auto* window : ImGui::GetCurrentContext()->Windows)
	{
		if (window->WasActive && !window->Hidden && !(window->Flags & ImGuiWindowFlags_NoMouseInputs)
			&& window->OuterRectClipped.Contains(ImVec2(cursor.x, cursor.y)))
		{
			return true;
		}
	}
	return false;
}

bool pickSurface(TerrainEditSystem& edits, vec2 cursor, vec3& hit)
{
	Ray ray;
	float distance;
	return !Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_RIGHT)
		&& !Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_MIDDLE) && !overInterface(cursor)
		&& ScenePickingSystem::makeScreenRay(cursor, ray, &distance)
		&& edits.raycast(ray.origin(), ray.direction(), distance, hit);
}
}

void TerrainEditingController::selectAction(EditorState& state, TerrainToolAction action)
{
	endStroke();
	state.clear();
	state.module = EditorModuleId::Terrain;
	state.terrainAction = action;
}

bool TerrainEditingController::handlePrimaryClick(const EditorState& state, vec2 cursor)
{
	if (!state.isTerrainActive())
	{
		return false;
	}

	auto* world = GameWorld::shared();
	auto* edits = world->getTerrainEditSystem();
	vec3 hit;
	if (world->getCurrentState() == GAME_STATE_RUNNING && edits && pickSurface(*edits, cursor, hit))
	{
		m_stroke = state.terrainAction;
		m_targetHeight = hit.y;
		m_lastCursor = cursor;
		m_lastStamp = hit;
		m_repeatTime = 0.f;
		if (stamp(m_stroke, hit, *edits) && m_stroke != TerrainToolAction::PaintSurface)
		{
			AudioSystem::shared()->playOneShotSound(AudioSystem::DefaultOneShotSound::DIGGING);
		}
	}
	return true;
}

void TerrainEditingController::endStroke()
{
	m_stroke = TerrainToolAction::None;
	m_repeatTime = 0.f;
}

void TerrainEditingController::updateBrush(const EditorState& state, float delta)
{
	auto* world = GameWorld::shared();
	auto* edits = world->getTerrainEditSystem();
	const vec2 cursor = Engine::shared()->getMousePos();
	vec3 hit;
	m_hasHover = state.isTerrainActive() && world->getCurrentState() == GAME_STATE_RUNNING
		&& edits && world->getMainRoot() && pickSurface(*edits, cursor, hit);
	if (!m_hasHover)
	{
		endStroke();
		if (m_previewVisible)
		{
			if (auto* preview = TerrainBrushPreview::find(world->getMainRoot()))
			{
				preview->setIsVisible(false);
			}
			m_previewVisible = false;
		}
		return;
	}

	if (m_stroke != state.terrainAction || !Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_LEFT))
	{
		endStroke();
		m_targetHeight = hit.y;
	}
	else
	{
		m_repeatTime += std::max(0.f, delta);
		advanceStroke(*edits, cursor, hit, false);
	}
	auto* preview = TerrainBrushPreview::ensure(world->getMainRoot());
	preview->updateBrush(state.terrainAction, hit, m_radius, vec3(m_boxHalfX, m_boxHalfY, m_boxHalfZ), m_targetHeight, *edits);
	m_previewVisible = true;
}

void TerrainEditingController::dragTo(const EditorState& state, vec2 cursor, bool releasing)
{
	if (m_stroke == TerrainToolAction::None)
	{
		return;
	}
	auto* world = GameWorld::shared();
	auto* edits = world->getTerrainEditSystem();
	vec3 hit;
	if (GameState::shared()->getPlayerMode() != PlayerMode::Builder || m_stroke != state.terrainAction
		|| world->getCurrentState() != GAME_STATE_RUNNING || !edits || !pickSurface(*edits, cursor, hit))
	{
		endStroke();
		return;
	}
	advanceStroke(*edits, cursor, hit, releasing);
	if (releasing)
	{
		endStroke();
	}
}

void TerrainEditingController::advanceStroke(TerrainEditSystem& edits, vec2 cursor, const vec3& hit, bool releasing)
{
	const bool box = m_stroke == TerrainToolAction::CarveBox || m_stroke == TerrainToolAction::RaiseBox;
	const float spacing = std::max(0.1f, 0.45f * (box ? std::min(m_boxHalfX, m_boxHalfZ) : m_radius));
	// A stationary stroke can move its own hit point as it builds up the ground.
	const bool cursorMoved = (cursor - m_lastCursor).length() >= 0.5f;
	const float distance = cursorMoved ? hit.distance(m_lastStamp) : 0.f;
	if (distance < spacing && m_repeatTime < StampInterval && !(releasing && cursorMoved))
	{
		return;
	}
	// Interpolate cursor rays so fast drags follow ridges instead of stamping a chord through them.
	const int count = std::clamp(static_cast<int>(std::ceil(distance / spacing)), 1, 128);
	for (int i = 1; i < count; ++i)
	{
		const vec2 p = m_lastCursor + (cursor - m_lastCursor) * (static_cast<float>(i) / count);
		vec3 intermediate;
		if (!pickSurface(edits, p, intermediate))
		{
			endStroke();
			return;
		}
		stamp(m_stroke, intermediate, edits);
	}
	stamp(m_stroke, hit, edits);
	m_lastStamp = hit;
	m_lastCursor = cursor;
	m_repeatTime = 0.f;
}

bool TerrainEditingController::hasTargetHeight() const
{
	return m_hasHover;
}

float TerrainEditingController::targetHeight() const
{
	return m_targetHeight;
}

bool TerrainEditingController::isActionSelected(const EditorState& state, TerrainToolAction action) const
{
	return state.module == EditorModuleId::Terrain && state.terrainAction == action;
}

float& TerrainEditingController::radius()
{
	return m_radius;
}

float& TerrainEditingController::strength()
{
	return m_strength;
}

float& TerrainEditingController::boxHalfX()
{
	return m_boxHalfX;
}

float& TerrainEditingController::boxHalfY()
{
	return m_boxHalfY;
}

float& TerrainEditingController::boxHalfZ()
{
	return m_boxHalfZ;
}

int& TerrainEditingController::materialIndex()
{
	return m_materialIndex;
}

bool TerrainEditingController::stamp(TerrainToolAction action, const vec3& hit, TerrainEditSystem& edits)
{
	TerrainSurfaceBrush brush;
	brush.centerWorld = hit;
	brush.radius = m_radius;
	brush.strength = m_strength;
	brush.targetHeight = m_targetHeight;
	brush.materialIndex = m_materialIndex;
	const vec3 halfBox(m_boxHalfX, m_boxHalfY, m_boxHalfZ);
	switch (action)
	{
	case TerrainToolAction::RaiseSurface: brush.tool = TerrainSurfaceTool::Raise; break;
	case TerrainToolAction::LowerSurface: brush.tool = TerrainSurfaceTool::Lower; break;
	case TerrainToolAction::Flatten: brush.tool = TerrainSurfaceTool::Flatten; break;
	case TerrainToolAction::Smooth: brush.tool = TerrainSurfaceTool::Smooth; break;
	case TerrainToolAction::PaintSurface: brush.tool = TerrainSurfaceTool::Paint; break;
	case TerrainToolAction::CarveSphere: return edits.deformSphere(hit, m_radius, m_strength).changed;
	case TerrainToolAction::RaiseSphere: return edits.deformSphere(hit, m_radius, -m_strength).changed;
	case TerrainToolAction::CarveBox: return edits.deformBox(hit, halfBox, m_strength).changed;
	case TerrainToolAction::RaiseBox: return edits.deformBox(hit, halfBox, -m_strength).changed;
	default: return false;
	}
	return edits.applySurfaceBrush(brush).changed;
}

} // namespace tzw
