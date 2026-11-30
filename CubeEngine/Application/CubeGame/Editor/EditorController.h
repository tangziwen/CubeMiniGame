#ifndef TZW_EDITOR_CONTROLLER_H
#define TZW_EDITOR_CONTROLLER_H

#include "CubeGame/Editor/EditorState.h"
#include "CubeGame/Editor/RailEditingController.h"
#include "CubeGame/Editor/TerrainEditingController.h"
#include "CubeGame/Editor/VegetationEditingController.h"

namespace tzw {

class InspectPanel;

class EditorController
{
public:
	EditorState& state();
	const EditorState& state() const;
	TerrainEditingController& terrain();
	RailEditingController& rail();
	VegetationEditingController& vegetation();

	void switchToTab(int tabIndex, EditorModuleId moduleId);
	void onFrameUpdate(float delta);
	bool onMousePress(int button, vec2 cursor, InspectPanel& inspectPanel);

private:
	EditorState m_state;
	TerrainEditingController m_terrainController;
	RailEditingController m_railController;
	VegetationEditingController m_vegetation;
	int m_activeTab = 0;
};

} // namespace tzw

#endif // TZW_EDITOR_CONTROLLER_H
