#pragma once

#include "CubeGame/Editor/EditorState.h"
#include "Base/Node.h"

namespace tzw {

class LinePrimitive;
class SpherePrimitive;
class TerrainEditSystem;

class TerrainBrushPreview : public Node
{
public:
	static TerrainBrushPreview* find(Node* root, const char* name = "TerrainBrushPreview");
	static TerrainBrushPreview* ensure(Node* root, const char* name = "TerrainBrushPreview");
	void updateSurfaceRing(const vec3& hit, float radius, const TerrainEditSystem& edits, bool erasing = false);
	void updateBrush(TerrainToolAction action, const vec3& hit, float radius, const vec3& halfBox,
		float targetHeight, const TerrainEditSystem& edits, vec2 gradient = {}, float hardness = 0.f);

private:
	TerrainBrushPreview();
	LinePrimitive* m_outline;
	SpherePrimitive* m_volume;
	TerrainToolAction m_lastAction = TerrainToolAction::None;
	int m_lastRevision = -1;
	vec3 m_lastHit;
	vec3 m_lastHalfBox;
	float m_lastRadius = 0.f;
	vec2 m_lastGradient;
	float m_lastHardness = 0.f;
	float m_lastHeight = 0.f;
};

} // namespace tzw
