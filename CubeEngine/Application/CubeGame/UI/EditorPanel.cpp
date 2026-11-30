#include "2D/GUIWindowMgr.h"
#include "EditorPanel.h"

#include "3D/Terrain/GameMap.h"
#include "Texture/TextureMgr.h"
#include "CubeGame/GameUISystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/GameState.h"
#include "CubeGame/Editor/BulldozerTarget.h"
#include "EngineSrc/Game/EditorCamera.h"
#include "Event/EventMgr.h"

#include <algorithm>

namespace tzw
{
namespace
{
vec2 toScreenPosition(vec2 eventPosition)
{
    return vec2(eventPosition.x, Engine::shared()->windowHeight() - eventPosition.y);
}

}

void EditorPanel::tools(GUIWindow& f)
{
    const char* names[] = {u8"地形", u8"建筑与景物", u8"植被", u8"铁路"};
    const EditorModuleId tabs[] = {EditorModuleId::Terrain, EditorModuleId::Placement, EditorModuleId::Vegetation,
                                   EditorModuleId::Rail};
    std::vector<GUIChoice> pages;
    for (int i = 0; i < 4; ++i)
    {
        auto module = tabs[i];
        pages.push_back({names[i], names[i], [this, i, module]
                         {
                             m_editorController.switchToTab(i, module);
                             m_parameters->resetScroll();
                         }});
    }
    const auto tab = tabs[f.addTabs("modules", std::move(pages), 96).selectedIndex()];
    auto& state = m_editorController.state();
    f.addCheckBox("bulldoze", u8"推土机 [B]", state.module == EditorModuleId::Bulldozer,
                  [this](bool) { toggleBulldozer(); });
    if (tab == EditorModuleId::Rail)
    {
        m_rail.tools(f);
        return;
    }
    if (tab == EditorModuleId::Placement)
    {
        f.addNote(u8"建筑与景物摆放尚未开放");
        return;
    }
    if (tab == EditorModuleId::Vegetation)
    {
        for (auto kind : {PlantKind::Tree, PlantKind::Grass})
        {
            const char* label = kind == PlantKind::Tree ? u8"树木" : u8"草丛";
            bool selected = state.module == EditorModuleId::Vegetation && state.plantKind == kind;
            auto& row = f.addCheckBox(label, label, selected,
                                      [this, kind](bool checked)
                                      {
                                          auto& state = m_editorController.state();
                                          state.clear();
                                          if (checked)
                                          {
                                              state.module = EditorModuleId::Vegetation;
                                              state.plantKind = kind;
                                          }
                                      });
            auto* vegetation = GameWorld::shared()->vegetation();
            row.setEnable(vegetation && vegetation->isAvailable(kind));
        }
        return;
    }
    const std::pair<const char*, TerrainToolAction> tools[] = {
        {u8"升高", TerrainToolAction::RaiseSurface},     {u8"降低", TerrainToolAction::LowerSurface},
        {u8"取高平整", TerrainToolAction::Flatten},      {u8"平滑", TerrainToolAction::Smooth},
        {u8"材质涂刷", TerrainToolAction::PaintSurface}, {u8"球形挖去", TerrainToolAction::CarveSphere},
        {u8"球形填土", TerrainToolAction::RaiseSphere},  {u8"盒形挖去", TerrainToolAction::CarveBox},
        {u8"盒形填土", TerrainToolAction::RaiseBox}};
    for (const auto& entry : tools)
    {
        auto action = entry.second;
        f.addCheckBox(entry.first, entry.first, m_editorController.terrain().isActionSelected(state, action),
                      [this, action](bool checked)
                      {
                          auto& state = m_editorController.state();
                          if (!checked)
                              state.clear();
                          else
                              m_editorController.terrain().selectAction(state, action);
                          m_parameters->resetScroll();
                      });
    }
}
void EditorPanel::parameters(GUIWindow& f)
{
    auto& state = m_editorController.state();
    f.addButton("cancel", u8"收起工具 [Esc]", [this] { m_editorController.state().clear(); });
    if (state.module == EditorModuleId::Rail)
    {
        m_rail.parameters(f);
        return;
    }
    if (state.module == EditorModuleId::Bulldozer)
    {
        f.addNote(u8"指向物件查看目标，左键拆除。");
        if (!GUIWindowMgr::shared()->coversScreenPoint(Engine::shared()->getMousePos()))
            f.addNote(BulldozerTarget::pick(Engine::shared()->getMousePos()).label());
        return;
    }
    if (state.module == EditorModuleId::Vegetation)
    {
        auto& v = m_editorController.vegetation();
        f.addButton("brush", v.brushMode ? u8"范围笔刷 · 切换为单株" : u8"单株 · 切换为范围笔刷",
                    [&v] { v.brushMode = !v.brushMode; });
        if (v.brushMode)
        {
            f.addSlider("radius", u8"半径 (m)", v.radius, 1, 12, [&v](float x) { v.radius = x; });
            auto kind = state.plantKind;
            f.addSlider("density", u8"密度 (株/m²)", v.density(kind), 0.01f, 2,
                        [&v, kind](float x) { v.density(kind) = x; });
            char area[96];
            float a = 3.14159265f * v.radius * v.radius;
            std::snprintf(area, sizeof(area), u8"面积 %.1f m² · 预计 %.1f 株", a, a * v.density(kind));
            f.addNote(area);
        }
        f.addNote(v.brushMode ? u8"单击种植一片，按住拖动连续涂刷" : u8"指向地面预览，单击种下一株");
        return;
    }
    if (!state.isTerrainActive())
        return;
    auto& t = m_editorController.terrain();
    bool box =
        state.terrainAction == TerrainToolAction::RaiseBox || state.terrainAction == TerrainToolAction::CarveBox;
    if (!box)
        f.addSlider("radius", u8"半径", t.radius(), 0.1f, 10, [&t](float v) { t.radius() = v; });
    if (state.terrainAction != TerrainToolAction::PaintSurface)
        f.addSlider("strength", u8"强度", t.strength(), 0, 1, [&t](float v) { t.strength() = v; });
    if (box)
    {
        f.addSlider("x", u8"X 半长", t.boxHalfX(), 0.1f, 10, [&t](float v) { t.boxHalfX() = v; });
        f.addSlider("y", u8"Y 半长", t.boxHalfY(), 0.1f, 10, [&t](float v) { t.boxHalfY() = v; });
        f.addSlider("z", u8"Z 半长", t.boxHalfZ(), 0.1f, 10, [&t](float v) { t.boxHalfZ() = v; });
    }
    if (state.terrainAction == TerrainToolAction::PaintSurface)
    {
        static auto* atlas = TextureMgr::shared()->getByPath("Texture/terrain_atlas.png");
        std::vector<GUIChoice> materials;
        for (int i = 0; i < TerrainMaterialCount; ++i)
        {
            GUIChoice choice{std::to_string(i), u8"材质 " + std::to_string(i), [&t, i] { t.materialIndex() = i; }};
            float u = (i % 4) * .25f, v = (i / 4) * .25f;
            choice.icon = atlas;
            choice.uv0 = {u + .015f, v + .015f};
            choice.uv1 = {u + .235f, v + .235f};
            materials.push_back(std::move(choice));
        }
        f.addGrid("materials", std::move(materials), 72, std::to_string(t.materialIndex()));
    }
    if (state.terrainAction == TerrainToolAction::Flatten)
    {
        f.addNote(u8"按下取高，拖动平整");
        if (t.hasTargetHeight())
            f.addNote(u8"目标高度 " + std::to_string(t.targetHeight()));
    }
    else
        f.addNote(u8"按住左键拖动笔刷");
}
void EditorPanel::camera(GUIWindow& f)
{
    auto* player = GameWorld::shared()->getPlayer();
    auto* cam = player ? player->editorCamera() : nullptr;
    if (!cam)
        return;
    bool city = cam->mode() == EditorCamera::Mode::CityBuilder;
    f.addButton("camera", city ? u8"建造镜头 · 切换到自由镜头" : u8"自由镜头 · 切换到建造镜头",
                [cam, city] { cam->setMode(city ? EditorCamera::Mode::Free : EditorCamera::Mode::CityBuilder); });
    if (city)
        f.addCheckBox("edge", u8"边缘滚动", cam->edgeScrolling,
                      [cam](bool enabled) { cam->edgeScrolling = enabled; });
}
void EditorPanel::updateUI(bool visible)
{
    m_camera->update(visible);
    m_tools->update(visible);
    m_parameters->update(visible && m_editorController.state().module != EditorModuleId::None);
    m_rail.update(visible);
    m_inspectPanel.update(visible);
}

void EditorPanel::invalidate()
{
    m_tools->invalidate();
    m_parameters->invalidate();
    m_rail.invalidate();
    m_inspectPanel.invalidate();
}
void EditorPanel::toggleBulldozer()
{
    invalidate();
    auto& state = m_editorController.state();
    const bool activate = state.module != EditorModuleId::Bulldozer;
    state.clear();
    if (activate)
        state.module = EditorModuleId::Bulldozer;
}

bool EditorPanel::onKeyRelease(int keyCode)
{
    if (GameState::shared()->getPlayerMode() != PlayerMode::Builder ||
        GameUISystem::shared()->isNeedShowWindow() ||
        GameWorld::shared()->getCurrentState() != GAME_STATE_RUNNING || EditorCamera::isInputBlocked())
        return false;
    if (keyCode == TZW_KEY_B)
    {
        toggleBulldozer();
        return true;
    }
    if (keyCode == TZW_KEY_ESCAPE && m_editorController.state().module != EditorModuleId::None)
    {
        invalidate();
        m_editorController.state().clear();
        return true;
    }
    return false;
}

void EditorPanel::onFrameUpdate(float delta)
{
    m_editorController.onFrameUpdate(delta);
    m_liveElapsed += delta;
    if (m_liveElapsed >= 0.2f)
    {
        m_liveElapsed = 0;
        m_rail.refreshRunningTrains();
    }
}

bool EditorPanel::onMousePress(int button, vec2 pos)
{
    bool handled = m_editorController.onMousePress(button, toScreenPosition(pos), m_inspectPanel);
    if (handled)
        invalidate();
    return handled;
}

bool EditorPanel::onMouseMove(vec2 pos)
{
    if (m_editorController.state().module == EditorModuleId::Bulldozer)
        m_parameters->invalidate();
    m_editorController.vegetation().dragTo(m_editorController.state(), toScreenPosition(pos));
    m_editorController.terrain().dragTo(m_editorController.state(), toScreenPosition(pos), false);
    return false;
}

bool EditorPanel::onMouseRelease(int button, vec2 pos)
{
    if (button == TZW_MOUSE_BUTTON_RIGHT && GameState::shared()->getPlayerMode() == PlayerMode::Builder &&
        !GameUISystem::shared()->isNeedShowWindow())
    {
        bool handled = m_editorController.rail().handleSecondaryClick(m_editorController.state());
        if (handled)
            invalidate();
        return handled;
    }
    if (button == TZW_MOUSE_BUTTON_LEFT)
    {
        m_editorController.vegetation().dragTo(m_editorController.state(), toScreenPosition(pos));
        m_editorController.vegetation().endStroke();
        m_editorController.terrain().dragTo(m_editorController.state(), toScreenPosition(pos), true);
    }
    return false;
}

EditorPanel::EditorPanel()
{
    m_tools->setContent([this](GUIWindow& f) { tools(f); });
    m_parameters->setContent([this](GUIWindow& f) { parameters(f); });
    m_camera->setContent([this](GUIWindow& f) { camera(f); });
    auto refresh = [this]
    {
        invalidate();
    };
    m_camera->setChangeAction([this] { m_camera->invalidate(); });
    m_tools->setChangeAction(refresh);
    m_parameters->setChangeAction(refresh);
    m_rail.setChangeAction(refresh);
    m_inspectPanel.setChangeAction(refresh);
    setStandaloneEventPriority(100);
    EventMgr::shared()->addStandaloneEventListener(this);
}

void EditorPanel::prepare()
{
    invalidate();
    m_camera->invalidate();
    m_editorController.state().clear();
    m_editorController.vegetation().endStroke();
    m_inspectPanel.close();
    m_rail.reset();
}

}
