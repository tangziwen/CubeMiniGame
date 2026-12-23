#include "TerrainEditingController.h"

#include "TerrainBrushPreview.h"
#include "BuilderPicking.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "AudioSystem/AudioSystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/GameState.h"
#include "CubeGame/LayoutWater.h"
#include "Scene/ScenePickingSystem.h"

#include <algorithm>
#include <cmath>

namespace tzw {

namespace
{
constexpr float StampInterval = 0.10f;

int waterAt(GameWorld* world, vec2 cursor)
{
	Ray ray;
	float limit;
	if (!world->water() || !BuilderPicking::acceptsWorldPointer(cursor) ||
		!ScenePickingSystem::makeScreenRay(cursor, ray, &limit))
		return -1;
	return world->water()->pick(ray, limit);
}
}

void TerrainEditingController::selectAction(EditorState& state, TerrainToolAction action)
{
	endStroke();
	if (!state.setMode(EditorMode::EditTerrain))
		return;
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
	if (state.terrainAction == TerrainToolAction::RemoveWater)
	{
		if (auto* water = world->water())
			water->remove(waterAt(world, cursor));
		return true;
	}
	vec3 hit;
	if (world->getCurrentState() == GAME_STATE_RUNNING && edits && BuilderPicking::pickTerrain(*edits, cursor, hit))
	{
		if (state.terrainAction == TerrainToolAction::Water)
		{
			hit.y += waterLevel;
			if (auto* water = world->water())
				water->place({hit, m_radius});
			return true;
		}
		m_stroke = state.terrainAction;
		m_anchor = hit;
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
	m_releasePending = false;
	m_repeatTime = 0.f;
}

void TerrainEditingController::updateBrush(const EditorState& state, float delta)
{
	auto* world = GameWorld::shared();
	auto* edits = world->getTerrainEditSystem();
	const vec2 cursor = Engine::shared()->getMousePos();
	vec3 hit;
	m_hasHover = state.isTerrainActive() && world->getCurrentState() == GAME_STATE_RUNNING
		&& edits && world->getMainRoot() && BuilderPicking::pickTerrain(*edits, cursor, hit);
	float previewRadius = m_radius;
	if (state.isTerrainActive() && state.terrainAction == TerrainToolAction::RemoveWater)
	{
		const auto* water = world->water();
		const auto* pool = water ? water->find(waterAt(world, cursor)) : nullptr;
		m_hasHover = pool && edits && world->getMainRoot();
		if (pool)
		{
			hit = pool->center;
			previewRadius = pool->radius;
		}
	}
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

	if (m_stroke != state.terrainAction || m_releasePending)
	{
		endStroke();
		m_anchor = hit;
		m_targetHeight = hit.y;
	}
	else
	{
		m_releasePending = !Engine::shared()->getMouseButton(TZW_MOUSE_BUTTON_LEFT);
		m_repeatTime += std::max(0.f, delta);
		// Wait for the queued release to stamp the end point. Continuous dragging uses
		// ordered pointer events, while a held brush repeats even without mouse motion.
		if (!m_releasePending && m_repeatTime >= StampInterval)
			advanceStroke(*edits, cursor, hit, false);
	}
	auto* preview = TerrainBrushPreview::ensure(world->getMainRoot());
	const bool slope = state.terrainAction == TerrainToolAction::Slope;
	const bool surface = slope || state.terrainAction == TerrainToolAction::RaiseSurface ||
		state.terrainAction == TerrainToolAction::LowerSurface || state.terrainAction == TerrainToolAction::Flatten ||
		state.terrainAction == TerrainToolAction::Smooth;
	float level = slope ? slopeHeight(hit) : m_targetHeight;
	if (state.terrainAction == TerrainToolAction::Water)
		level = hit.y + waterLevel;
	preview->updateBrush(state.terrainAction, hit, previewRadius, vec3(m_boxHalfX, m_boxHalfY, m_boxHalfZ),
		level, *edits, slope ? gradient() : vec2(), surface ? hardness : 0.f);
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
		|| world->getCurrentState() != GAME_STATE_RUNNING || !edits || !BuilderPicking::pickTerrain(*edits, cursor, hit))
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
		if (!BuilderPicking::pickTerrain(edits, p, intermediate))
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
	return state.mode() == EditorMode::EditTerrain && state.terrainAction == action;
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

vec2 TerrainEditingController::gradient() const
{
	const float a = direction * .01745329252f;
	return vec2(std::cos(a), std::sin(a)) * (grade * .01f);
}

float TerrainEditingController::slopeHeight(vec3 position) const
{
	const vec3 delta = position - m_anchor;
	return m_anchor.y + vec2::DotProduct(gradient(), vec2(delta.x, delta.z));
}

bool TerrainEditingController::stamp(TerrainToolAction action, const vec3& hit, TerrainEditSystem& edits)
{
	TerrainSurfaceBrush brush;
	brush.centerWorld = hit;
	brush.radius = m_radius;
	brush.strength = m_strength;
	brush.targetHeight = m_targetHeight;
	brush.materialIndex = m_materialIndex;
	brush.hardness = hardness;
	const vec3 halfBox(m_boxHalfX, m_boxHalfY, m_boxHalfZ);
	switch (action)
	{
	case TerrainToolAction::RaiseSurface: brush.tool = TerrainSurfaceTool::Raise; break;
	case TerrainToolAction::LowerSurface: brush.tool = TerrainSurfaceTool::Lower; break;
	case TerrainToolAction::Flatten: brush.tool = TerrainSurfaceTool::Flatten; break;
	case TerrainToolAction::Slope:
		brush.tool = TerrainSurfaceTool::Slope;
		brush.targetHeight = slopeHeight(hit);
		brush.gradient = gradient();
		break;
	case TerrainToolAction::Smooth: brush.tool = TerrainSurfaceTool::Smooth; break;
	case TerrainToolAction::PaintSurface: brush.tool = TerrainSurfaceTool::Paint; break;
	case TerrainToolAction::CarveSphere: return edits.deformSphere(hit, m_radius, m_strength).changed;
	case TerrainToolAction::RaiseSphere: return edits.deformSphere(hit, m_radius, -m_strength).changed;
	case TerrainToolAction::CarveBox: return edits.deformBox(hit, halfBox, m_strength).changed;
	case TerrainToolAction::RaiseBox: return edits.deformBox(hit, halfBox, -m_strength).changed;
	default: return false;
	}
	const bool changed = edits.applySurfaceBrush(brush).changed;
	if (changed && followVegetation && action != TerrainToolAction::PaintSurface)
		if (auto* plants = GameWorld::shared()->vegetation())
			plants->followSurface(edits, hit, m_radius, m_radius + 2.f);
	return changed;
}

} // namespace tzw
