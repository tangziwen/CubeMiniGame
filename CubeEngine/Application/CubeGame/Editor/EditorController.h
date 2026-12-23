#ifndef TZW_EDITOR_CONTROLLER_H
#define TZW_EDITOR_CONTROLLER_H

#include "CubeGame/Editor/EditorState.h"
#include "CubeGame/Editor/SceneryEditingController.h"
#include "CubeGame/Editor/RailEditingController.h"
#include "CubeGame/Editor/TerrainEditingController.h"
#include "CubeGame/Editor/VegetationEditingController.h"

namespace tzw {

class InspectPanel;
namespace BuilderPicking { struct WorldHit; }
enum class BuilderPage { None, Terrain, Vegetation, Build, Rail, Tools };

class EditorController
{
public:
	EditorState& state();
	const EditorState& state() const;
	TerrainEditingController& terrain();
	RailEditingController& rail();
	VegetationEditingController& vegetation();

	SceneryEditingController& scenery() { return m_scenery; }
	BuilderPage page() const { return m_page; }
	void browse(BuilderPage page);
	SceneryCategory category() const;
	void browseCategory(SceneryCategory category);
	bool cancelPreview(bool visible);
	bool onSecondaryClick() { return cancelPreview(m_previewAtCursor); }
	void closeTools();
	void clearTool();
	void beginTool();
	void toggleBulldozer();
	bool sampleScenery(const ScenerySystem& system, int leaf);
	void inspectHit(const BuilderPicking::WorldHit& hit, const ScenerySystem* system);
	bool hidden = false;
	void onFrameUpdate(float delta);
	bool onMousePress(int button, vec2 cursor, InspectPanel& inspectPanel);

private:
	BuilderPage m_page = BuilderPage::None;
	bool m_previewAtCursor = false;
	SceneryCategory m_category = SceneryCategory::Basic;
	EditorState m_state;
	TerrainEditingController m_terrainController;
	RailEditingController m_railController;
	VegetationEditingController m_vegetation;
	SceneryEditingController m_scenery;
};

} // namespace tzw

#endif // TZW_EDITOR_CONTROLLER_H
