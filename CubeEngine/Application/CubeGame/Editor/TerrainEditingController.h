#ifndef TZW_TERRAIN_EDITING_CONTROLLER_H
#define TZW_TERRAIN_EDITING_CONTROLLER_H

#include "CubeGame/Editor/EditorState.h"
#include "Math/vec3.h"

namespace tzw {

class TerrainEditSystem;

class TerrainEditingController
{
public:
	void selectAction(EditorState& state, TerrainToolAction action);
	bool handlePrimaryClick(const EditorState& state, vec2 cursor);
	void dragTo(const EditorState& state, vec2 cursor, bool releasing);
	void updateBrush(const EditorState& state, float delta);
	void endStroke();
	bool previewVisible() const { return m_previewVisible; }
	bool hasTargetHeight() const;
	float targetHeight() const;
	bool isActionSelected(const EditorState& state, TerrainToolAction action) const;

	float& radius();
	float& strength();
	float& boxHalfX();
	float& boxHalfY();
	float& boxHalfZ();
	int& materialIndex();
	float hardness = 0.f;
	float grade = 20.f, direction = 0.f;
	float waterLevel = .2f;
	bool followVegetation = true;

private:
	vec2 gradient() const;
	float slopeHeight(vec3 position) const;
	vec3 m_anchor;
	void advanceStroke(TerrainEditSystem& edits, vec2 cursor, const vec3& hit, bool releasing);
	bool stamp(TerrainToolAction action, const vec3& hit, TerrainEditSystem& edits);
	TerrainToolAction m_stroke = TerrainToolAction::None;
	vec3 m_lastStamp;
	vec2 m_lastCursor;
	float m_repeatTime = 0.0f;
	float m_targetHeight = 0.0f;
	bool m_hasHover = false;
	bool m_releasePending = false;
	bool m_previewVisible = false;

	float m_radius = 2.0f;
	float m_strength = 0.5f;
	float m_boxHalfX = 2.0f;
	float m_boxHalfY = 2.0f;
	float m_boxHalfZ = 2.0f;
	int m_materialIndex = 0;
};

} // namespace tzw

#endif // TZW_TERRAIN_EDITING_CONTROLLER_H
