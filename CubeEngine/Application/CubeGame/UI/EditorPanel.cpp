#include "2D/GUIWindowMgr.h"
#include "2D/WorldGuiProjector.h"
#include "2D/NotificationSystem.h"
#include "Font/FontMgr.h"
#include <filesystem>
#include <fstream>
#include "EditorPanel.h"
#include "BuilderToolbar.h"
#include "BuilderOverlay.h"
#include "CubeGame/Editor/BuilderPicking.h"
#include <cmath>

#include "3D/Terrain/GameMap.h"
#include "Texture/TextureMgr.h"
#include "CubeGame/GameUISystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/GameState.h"
#include "EngineSrc/Game/EditorCamera.h"
#include "Event/EventMgr.h"

#include <algorithm>

namespace tzw
{
namespace
{
std::filesystem::path groupingPreference()
{
    return Engine::shared()->getRootDir() / "Data/PlayerData/BuilderGrouping.txt";
}

vec2 toScreenPosition(vec2 eventPosition)
{
    return vec2(eventPosition.x, Engine::shared()->windowHeight() - eventPosition.y);
}

}

void EditorPanel::setSmartGrouping(bool enabled)
{
    auto& edit = m_editorController.scenery();
    if (edit.smartGrouping == enabled)
        return;
    edit.smartGrouping = enabled;
    edit.brush = SceneryEditingController::Brush::Single;
    edit.hasStart = edit.drawing = false;
    const auto path = groupingPreference();
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream out(path);
    if (error || !(out << (enabled ? "Smart" : "Independent") << std::endl))
        NotificationSystem::shared()->push(u8"归属设置仅本次生效，无法写入偏好文件", NotificationLevel::Warning);
}

void EditorPanel::updatePlacementHint(bool visible)
{
    const auto& edit = m_editorController.scenery();
    const auto& text = edit.placementHint;
    if (!visible || text.empty())
    {
        if (m_placementHint)
            m_placementHint->setIsVisible(false);
        return;
    }
    auto* layer = GUIWindowMgr::shared()->windowLayer();
    if (!layer)
        return;
    if (!m_placementHint)
    {
        m_placementHint = GUIFrame::create(vec4(.08f,.105f,.14f,.95f));
        m_placementHint->setCornerRadius(9);
        m_placementHint->setLocalPriority(1039);
        m_hintText = LabelNew::create(FontMgr::shared()->getSmallFont());
        m_hintText->setPos2D(10, 9);
        m_placementHint->addChild(m_hintText);
        layer->addChild(m_placementHint);
    }
    m_hintText->setColor(edit.previewBlocked ? vec4(1,.4f,.35f,1) : vec4(1,.79f,.3f,1));
    if (m_hintText->getString() != text)
    {
        m_hintText->setString(text);
        m_placementHint->setContentSize(m_hintText->getContentSize() + vec2(20, 16));
    }
    const vec2 mouse = WorldGuiProjector::screenToGui(Engine::shared()->getMousePos());
    const vec2 size = m_placementHint->getContentSize();
    const vec2 limit = Engine::shared()->winSize() - size - vec2(8, 8);
    const float lift = edit.hasStart ? 82.f : 46.f;
    const float y = std::max(0.f, mouse.y + lift <= limit.y ? mouse.y + lift : mouse.y - size.y - 38.f);
    float right = limit.x;
    if (m_parameters->getIsVisible())
    {
        const vec2 panel = m_parameters->getPos2D();
        if (mouse.x < panel.x && y + size.y > panel.y && y < panel.y + m_parameters->getContentSize().y)
            right = std::min(right, panel.x - size.x - 8);
    }
    const float x = mouse.x + 32 <= right ? mouse.x + 32 : mouse.x - size.x - 32;
    m_placementHint->setPos2D(std::max(0.f, x), y);
    m_placementHint->setIsVisible(true);
}

void EditorPanel::closeTools()
{
    m_showGroups = false;
    m_editorController.closeTools();
    m_parameters->resetScroll();
    invalidate();
}

void EditorPanel::leaveGroup(bool keepSelection)
{
    auto& state = m_editorController.state();
    auto* system = GameWorld::shared()->scenery();
    if (!state.inGroup() || !system)
        return;
    auto& edit = m_editorController.scenery();
    edit.leave(state, *system);
    if (!keepSelection)
        edit.selected = 0;
    closeTools();
}

void EditorPanel::categories(GUIWindow& f)
{
    const auto& state = m_editorController.state();
    const bool group = state.inGroup();
    auto page = [this, &f](Page next, int icon, const char* name, const char* tip)
    {
        BuilderToolbar::tool(f, icon, name, tip, [this, next]
        {
            m_editorController.browse(next);
            m_showGroups = false;
            m_parameters->resetScroll();
        }, m_editorController.page() == next);
    };
    if (!group)
    {
        page(Page::Terrain, 0, u8"地形", u8"塑形、挖填、地表材质与水面");
        page(Page::Vegetation, 1, u8"植被", u8"单株、混种、沿路径种植与擦除");
    }
    page(Page::Build, 2, u8"建造", group ? u8"向当前组添加物件" : u8"积木、基座、构件、装饰与车站");
    if (!group)
        page(Page::Rail, 4, u8"铁路", u8"铺轨、路点、线路与列车");
    page(Page::Tools, 5, u8"工具", group ? u8"选择与吸取组内部件" : u8"选择、吸取与查看已有组");
    BuilderToolbar::tool(f, 6, group ? u8"删部件" : u8"拆除", group ? u8"只删除当前组内单件 [B]" : u8"拆除散件或整组 [B]",
                         [this] { toggleBulldozer(); }, state.isRemoving());
    if (group)
        BuilderToolbar::tool(f, 38, u8"完成", u8"完成组内编辑，回到世界", [this] { leaveGroup(true); });
}

void EditorPanel::tools(GUIWindow& f)
{
    auto& state = m_editorController.state();
    auto& edit = m_editorController.scenery();
    if (m_editorController.page() == Page::Tools)
    {
        BuilderToolbar::tool(f, 5, u8"选择", state.inGroup() ? u8"选择当前组内的部件" : u8"点选检查对象 · 双击进入组",
                             [this] { closeTools(); }, state.canInspect() && !m_showGroups);
        BuilderToolbar::tool(f, 12, u8"吸取", u8"点击部件，继续放置同款", [this, &state]
        {
            const bool active = state.isSampling();
            m_showGroups = false;
            m_editorController.beginTool();
            if (!active)
                state.setMode(state.inGroup() ? EditorMode::GroupSamplePart : EditorMode::SampleObject);
        }, state.isSampling());
        if (state.inGroup())
        {
            const auto* system = GameWorld::shared()->scenery();
            if (system && system->find(state.groupId()) && system->find(state.groupId())->station)
            {
                BuilderToolbar::tool(f,28,u8"站内铺轨",u8"仅纳入新铺的轨道，不扩展至相邻轨道",[this,&state]
                {
                    m_editorController.beginTool();
                    state.setMode(EditorMode::StationLayTrack);
                    state.rail = {RailEditDomain::Track,RailTrackAction::AddTrack};
                },state.mode()==EditorMode::StationLayTrack);
                BuilderToolbar::tool(f,29,u8"纳入轨道",u8"点击未归属的通过线或道岔分支",[this,&state]
                {
                    m_editorController.beginTool();
                    state.setMode(EditorMode::StationIncludeTrack);
                },state.mode()==EditorMode::StationIncludeTrack);
            }
        }
        else
        {
            BuilderToolbar::tool(f, 3, u8"组列表", u8"选择已有建筑", [this]
            {
                m_editorController.beginTool();
                m_inspectPanel.close();
                m_showGroups = !m_showGroups;
            }, m_showGroups);
        }
        return;
    }
    if (m_editorController.page() == Page::Rail)
    {
        m_rail.tools(f);
        return;
    }
    if (m_editorController.page() == Page::Build)
    {
        auto* system = GameWorld::shared()->scenery();
        if (!system)
            return;
        auto tab = [this, &f](SceneryCategory category, const char* name)
        {
            f.addToolTab(name, name, [this, category]
            {
                m_editorController.browseCategory(category);
                m_parameters->resetScroll();
            }, m_editorController.category() == category);
        };
        tab(SceneryCategory::Basic, u8"基础物件");
        tab(SceneryCategory::Foundation, u8"建筑基座");
        tab(SceneryCategory::Structure, u8"建筑构件");
        tab(SceneryCategory::Decoration, u8"装饰景物");
        tab(SceneryCategory::Station, u8"车站构件");
        if (!state.inGroup())
            tab(SceneryCategory::Prefab, u8"预制建筑");

        for (const auto& def : system->catalog())
        {
            if (def.category != m_editorController.category() ||
                (def.trackKit && state.inGroup() && !system->find(state.groupId())->station))
                continue;
            const bool active = state.isPlacing() && edit.definition == def.id;
            const bool startsGroup = !state.inGroup() && def.groupStarter && (edit.smartGrouping || def.trackKit);
            const char* hint = startsGroup ? (def.stationPart() ? u8"空地新建车站 · 智能模式下可接入附近月台" :
                u8"空地新建建筑组 · 紧邻构件时可加入已有组") :
                def.isTemplate() ? u8"放下即成组 · 双击编辑部件" :
                def.sockets.empty() ? u8"网格放置 · 按住 Shift 自由摆放" : u8"靠近匹配的接口自动拼接";
            auto select = [this, &edit, &state, active, id = def.id]
            {
                m_editorController.beginTool();
                if (!active)
                    edit.choose(state, id);
                m_parameters->resetScroll();
            };
            auto& button = BuilderToolbar::tool(f, def.icon, def.name, hint, select, active);
            BuilderToolbar::groupBadge(button, startsGroup || def.isTemplate());
        }
        return;
    }
    if (m_editorController.page() == Page::Vegetation)
    {
        auto& v = m_editorController.vegetation();
        using Mode = VegetationEditingController::Mode;
        auto plant = [&](int icon, const char* title, PlantKind kind, bool mixed, bool erase)
        {
            const bool selected = state.mode() == EditorMode::PlaceVegetation &&
                (erase ? v.mode == Mode::Erase : v.mode != Mode::Erase && v.mixed == mixed && state.plantKind == kind);
            auto& row = BuilderToolbar::tool(f, icon, title, erase ? u8"只擦除树木和草丛" : u8"可选范围涂刷或沿路径种植",
                [this, &state, &v, kind, mixed, erase, selected]
            {
                m_editorController.beginTool();
                if (!selected && state.setMode(EditorMode::PlaceVegetation))
                {
                    state.plantKind = kind;
                    v.mixed = mixed;
                    if (erase)
                        v.mode = Mode::Erase;
                    else if (v.mode == Mode::Erase || (mixed && v.mode == Mode::Single))
                        v.mode = Mode::Density;
                }
                m_parameters->resetScroll();
            }, selected);
            auto* plants = GameWorld::shared()->vegetation();
            row.setEnable(plants && (erase || (plants->isAvailable(kind) &&
                          (!mixed || plants->isAvailable(PlantKind::Grass)))));
        };
        plant(17, u8"树木", PlantKind::Tree, false, false);
        plant(18, u8"草丛", PlantKind::Grass, false, false);
        plant(1, u8"混种", PlantKind::Tree, true, false);
        plant(6, u8"擦除", PlantKind::Tree, false, true);
        return;
    }
    const std::pair<const char*, TerrainToolAction> tools[] = {
        {u8"升高", TerrainToolAction::RaiseSurface}, {u8"降低", TerrainToolAction::LowerSurface},
        {u8"取高平整", TerrainToolAction::Flatten}, {u8"平滑", TerrainToolAction::Smooth},
        {u8"材质", TerrainToolAction::PaintSurface}, {u8"球形挖去", TerrainToolAction::CarveSphere},
        {u8"球形填土", TerrainToolAction::RaiseSphere}, {u8"盒形挖去", TerrainToolAction::CarveBox},
        {u8"盒形填土", TerrainToolAction::RaiseBox}, {u8"坡面", TerrainToolAction::Slope},
        {u8"水面", TerrainToolAction::Water}, {u8"移除水面", TerrainToolAction::RemoveWater}};
    int icon = 8;
    for (const auto& entry : tools)
    {
        auto action = entry.second;
        const bool selected = m_editorController.terrain().isActionSelected(state, action);
        const bool water = action == TerrainToolAction::Water || action == TerrainToolAction::RemoveWater;
        const int image = action == TerrainToolAction::Slope ? 22 : water ? (action == TerrainToolAction::Water ? 12 : 6) : icon++;
        BuilderToolbar::tool(f, image, entry.first, water ? u8"单击调整水面" : u8"按住左键连续涂刷", [this, &state, action, selected]
        {
            m_editorController.beginTool();
            if (!selected)
                m_editorController.terrain().selectAction(state, action);
            m_parameters->resetScroll();
        }, selected);
    }
}

void EditorPanel::parameters(GUIWindow& f)
{
    auto& state = m_editorController.state();
    auto& edit = m_editorController.scenery();
    const auto tool = BuilderFeedback::choose(m_editorController);
    f.setTitleStyle(BuilderFeedback::color(tool.theme));
    f.setTitle(m_showGroups ? u8"组列表" : tool.action ? tool.action : u8"工具");
    if (state.isRemoving())
    {
        f.addButton("resume", u8"结束拆除 [Esc]", [this] { toggleBulldozer(); });
        if (!edit.demolitionLabel.empty())
            f.addNote(edit.demolitionLabel);
        return;
    }
    if (state.isPlacing() || state.isSampling() || state.isTransforming() || state.mode() == EditorMode::AssignToGroup || m_showGroups)
    {
        sceneryFields(f);
        return;
    }
    f.addButton("cancel", state.rail.isLineControlEditState() ? u8"结束编辑 [Esc]" : u8"收起 [右键 / Esc]",
                [this] { closeTools(); });
    if (state.mode() == EditorMode::StationIncludeTrack)
    {
        f.addNote(u8"青色可纳入 · 红色已归站");
        return;
    }
    if (state.isRailActive())
    {
        m_rail.parameters(f);
        return;
    }
    if (state.mode() == EditorMode::PlaceVegetation)
    {
        auto& v = m_editorController.vegetation();
        using Mode = VegetationEditingController::Mode;
        if (v.mode == Mode::Erase)
        {
            f.addSlider("radius", u8"擦除半径 (m)", v.radius, .25f, 12, [&v](float x) { v.radius = x; });
            return;
        }
        f.flow(68);
        if (!v.mixed)
            f.addButton("single", u8"单株", [&v] { v.mode = Mode::Single; }, v.mode == Mode::Single);
        f.addButton("densityBrush", u8"范围", [&v] { v.mode = Mode::Density; }, v.mode == Mode::Density);
        f.addButton("path", u8"沿路径", [&v] { v.mode = Mode::Path; }, v.mode == Mode::Path);
        f.stack();
        if (v.mode == Mode::Density)
        {
            f.addSlider("radius", u8"半径 (m)", v.radius, .25f, 12, [&v](float x) { v.radius = x; });
            const auto kind = state.plantKind;
            f.addSlider("density", u8"密度 (株/平方米)", v.density(kind), 0.01f, 2,
                        [&v, kind](float x) { v.density(kind) = x; });
            char area[112];
            float a = 3.14159265f * v.radius * v.radius;
            std::snprintf(area, sizeof(area), u8"%.1f 平方米 · 间距过滤前约 %.1f 株", a, a * v.density(kind));
            f.addNote(area);
        }
        if (v.mixed)
            f.addSlider("mix", u8"树木占比", v.treeFraction, 0, 1, [&v](float x) { v.treeFraction = x; });
        if (v.mode == Mode::Path)
            f.addSlider("pathStep", u8"沿线间隔 (m)", v.pathStep, .1f, 10, [&v](float x) { v.pathStep = x; });
        f.addSlider("spacing", u8"最小间距 (m)", v.spacing, 0, 5, [&v](float x) { v.spacing = x; });
        if (v.mode == Mode::Path)
            f.addNote(u8"拖动画线 · 圆圈表示间距");
        return;
    }
    if (!state.isTerrainActive())
        return;
    auto& t = m_editorController.terrain();
    if (state.terrainAction == TerrainToolAction::RemoveWater)
    {
        f.addNote(u8"移除橙色区域");
        return;
    }
    bool box =
        state.terrainAction == TerrainToolAction::RaiseBox || state.terrainAction == TerrainToolAction::CarveBox;
    if (!box)
        f.addSlider("radius", u8"半径", t.radius(), 0.1f, 10, [&t](float v) { t.radius() = v; });
    if (state.terrainAction == TerrainToolAction::Water)
    {
        f.addSlider("level", u8"高出地面 (m)", t.waterLevel, .02f, 5.f, [&t](float v) { t.waterLevel = v; });
        f.addNote(u8"水位决定岸线");
        return;
    }
    const bool surface = !box && state.terrainAction != TerrainToolAction::CarveSphere &&
        state.terrainAction != TerrainToolAction::RaiseSphere && state.terrainAction != TerrainToolAction::PaintSurface;
    if (surface)
    {
        f.addSlider("hardness", u8"边缘硬度", t.hardness, 0, 1, [&t](float v) { t.hardness = v; });
        f.addCheckBox("follow", u8"植被随地表升降", t.followVegetation,
                      [&t](bool follow) { t.followVegetation = follow; });
    }
    if (state.terrainAction == TerrainToolAction::Slope)
    {
        f.addSlider("grade", u8"坡度 (%)", t.grade, 0, 100, [&t](float v) { t.grade = v; });
        f.addSlider("direction", u8"上坡方向 (°)", t.direction, 0, 360, [&t](float v) { t.direction = v; });
        f.addNote(u8"按下取高，沿金线方向上坡");
    }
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
        f.addNote(u8"中键平移 · 右键旋转 · 滚轮缩放");
    if (city)
        f.addCheckBox("edge", u8"边缘滚动", cam->edgeScrolling,
                      [cam](bool enabled) { cam->edgeScrolling = enabled; });
    auto& views = GameWorld::shared()->bookmarks();
    f.flow(103);
    for (size_t i = 0; i < CameraBookmarks::Count; ++i)
    {
        const auto n = std::to_string(i + 1);
        f.addButton("store" + n, (views.occupied(i) ? u8"更新 " : u8"记录 ") + n,
                    [cam, &views, i] { views.record(i, *cam); });
        f.addButton("view" + n, u8"回到书签 " + n, [cam, &views, i] { views.recall(i, *cam); })
            .setEnable(views.occupied(i));
    }
    f.stack();
}
void EditorPanel::updateUI(bool visible)
{
    visible = visible && !hidden();
    auto& edit = m_editorController.scenery();
    const auto& state = m_editorController.state();
    const auto& markers = edit.socketMarkers;
    const bool inGroup = state.inGroup();
    const auto tool = visible ? BuilderFeedback::choose(m_editorController) : BuilderFeedback::Tool{};
    const bool showOverlay = visible && (inGroup || tool.action || !markers.empty());
    if (!m_overlay && showOverlay && GUIWindowMgr::shared()->windowLayer())
    {
        m_overlay = new BuilderOverlay();
        m_overlay->setLocalPriority(1000);
        GUIWindowMgr::shared()->windowLayer()->addChild(m_overlay);
    }
    if (m_overlay)
    {
        m_overlay->setIsVisible(showOverlay);
        if (showOverlay)
        {
            m_overlay->update(inGroup, markers);
            m_overlay->updateBanner(tool);
        }
    }
    const auto* system = GameWorld::shared()->scenery();
    const auto* group = system ? system->find(state.inGroup() ? state.groupId() : edit.selected) : nullptr;
    if (group && group->isGroup() && system->revision() != m_groupRevision)
    {
        m_groupRevision = system->revision();
        m_groupPanel->invalidate();
    }
    if (!state.canInspect() || edit.selected != m_advancedSelection)
        m_advancedSelection = 0;
    if (!visible || !group || state.inGroup() || edit.selected != m_removeStation)
        m_removeStation = 0;
    m_groupPanel->update(visible && group && group->isGroup());
    m_camera->update(visible && m_cameraOpen);
    m_categories->update(visible);
    m_tools->setToolbarOffset({0, 24 + m_categories->getContentSize().y});
    m_tools->update(visible && m_editorController.page() != Page::None);
    m_parameters->update(visible && (!state.canInspect() || m_showGroups));
    updatePlacementHint(visible);
    m_rail.update(visible && !state.inGroup() && !state.isRemoving());
    m_inspectPanel.update(visible && !m_showGroups);
    m_feedback.updateCursor(tool.cursor);
}

void EditorPanel::invalidate()
{
    m_groupPanel->invalidate();
    m_categories->invalidate();
    m_tools->invalidate();
    m_parameters->invalidate();
    m_rail.invalidate();
    m_inspectPanel.invalidate();
}

void EditorPanel::toggleBulldozer()
{
    m_showGroups = false;
    m_inspectPanel.close();
    m_editorController.toggleBulldozer();
    m_parameters->resetScroll();
    invalidate();
}

bool EditorPanel::onKeyPress(int key)
{
    if (key == TZW_KEY_LEFT_SHIFT || key == TZW_KEY_RIGHT_SHIFT)
        m_editorController.scenery().shift = true;
    return false;
}

bool EditorPanel::onKeyRelease(int key)
{
    auto& edit = m_editorController.scenery();
    auto& state = m_editorController.state();
    if (key == TZW_KEY_LEFT_SHIFT || key == TZW_KEY_RIGHT_SHIFT)
        edit.shift = false;
    if (GameState::shared()->getPlayerMode() != PlayerMode::Builder ||
        GameUISystem::shared()->isNeedShowWindow() ||
        GameWorld::shared()->getCurrentState() != GAME_STATE_RUNNING || EditorCamera::isInputBlocked())
        return false;
    auto* system = GameWorld::shared()->scenery();
    if (key == TZW_KEY_ESCAPE && m_rail.stopFollowing())
        return true;
    if (key == TZW_KEY_H || (hidden() && key == TZW_KEY_ESCAPE))
    {
        m_editorController.hidden = !hidden();
        edit.drawing = false;
        m_editorController.terrain().endStroke();
        m_editorController.vegetation().endStroke();
    }
    else if (hidden())
        return false;
    else if (key == TZW_KEY_B)
        toggleBulldozer();
    else if (key == TZW_KEY_ESCAPE)
    {
        if (edit.gizmo.dragging())
            edit.gizmo.cancel();
        else if (!state.canInspect())
            m_editorController.clearTool();
        else if (edit.selected)
            edit.selected = 0;
        else if (state.inGroup())
            leaveGroup(true);
        else if (m_inspectPanel.isOpen())
            m_inspectPanel.close();
        else if (m_editorController.page() != Page::None)
            closeTools();
        else if (m_cameraOpen)
            m_cameraOpen = false;
        else
            return false;
    }
    else if (system && edit.selected && state.canInspect() && key == TZW_KEY_DELETE)
        edit.deleteSelection(state, *system);
    else if (system && edit.selected && state.canInspect() && key == TZW_KEY_C)
    {
        m_editorController.clearTool();
        state.setMode(state.inGroup() ? EditorMode::GroupDuplicatePart : EditorMode::DuplicateObject);
        m_parameters->resetScroll();
    }
    else if (state.isPlacing() && key == TZW_KEY_T)
        edit.yaw = std::remainder(edit.yaw + 90.f, 360.f);
    else if (state.isPlacing() && (key == TZW_KEY_PAGE_UP || key == TZW_KEY_PAGE_DOWN))
        edit.height += key == TZW_KEY_PAGE_UP ? edit.step : -edit.step;
    else
        return false;
    invalidate();
    return true;
}

void EditorPanel::onFrameUpdate(float delta)
{
    m_rail.updateView();
    const auto previous = m_editorController.scenery().demolitionLabel;
    m_editorController.onFrameUpdate(delta);
    if (previous != m_editorController.scenery().demolitionLabel)
        m_parameters->invalidate();
    m_liveElapsed += delta;
    if (m_liveElapsed >= 0.2f)
    {
        m_liveElapsed = 0;
        m_rail.refreshRunningTrains();
    }
}

bool EditorPanel::onMousePress(int button, vec2 pos)
{
    const bool sampling = m_editorController.state().isSampling();
    bool handled = m_editorController.onMousePress(button, toScreenPosition(pos), m_inspectPanel);
    if (sampling && m_editorController.state().isPlacing())
        m_parameters->resetScroll();
    if (handled && !m_editorController.state().isRemoving())
    {
        m_showGroups = false;
        invalidate();
    }
    return handled;
}

bool EditorPanel::onMouseMove(vec2 pos)
{
    if (hidden() || m_editorController.state().isRemoving() || GameState::shared()->getPlayerMode() != PlayerMode::Builder ||
        GameUISystem::shared()->isNeedShowWindow())
        return false;
    m_editorController.scenery().drag(m_editorController.state(), toScreenPosition(pos));
    m_editorController.vegetation().dragTo(m_editorController.state(), toScreenPosition(pos));
    m_editorController.terrain().dragTo(m_editorController.state(), toScreenPosition(pos), false);
    return false;
}

bool EditorPanel::onMouseRelease(int button, vec2 pos)
{
    if (button == TZW_MOUSE_BUTTON_LEFT)
    {
        auto& edit = m_editorController.scenery();
        edit.drawing = false;
        if (edit.gizmo.dragging())
        {
            auto* system = GameWorld::shared()->scenery();
            if (!hidden() && system && m_editorController.state().canInspect() &&
                !GameUISystem::shared()->isNeedShowWindow() && BuilderPicking::acceptsWorldPointer(toScreenPosition(pos)))
                edit.gizmo.commit(*system, edit.selected, toScreenPosition(pos), edit.step, edit.shift);
            else
                edit.gizmo.cancel();
            invalidate();
            return true;
        }
    }
    if (hidden() || m_editorController.state().isRemoving())
        return false;
    if (button == TZW_MOUSE_BUTTON_RIGHT && GameState::shared()->getPlayerMode() == PlayerMode::Builder &&
        !GameUISystem::shared()->isNeedShowWindow())
    {
        if (GameWorld::shared()->getCurrentState() != GAME_STATE_RUNNING ||
            GUIWindowMgr::shared()->coversScreenPoint(toScreenPosition(pos)) || EditorCamera::isMouseInputBlocked())
            return false;
        const bool handled = m_editorController.onSecondaryClick();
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
    m_inspectPanel.setSceneryContent([this](GUIWindow& f) { sceneryFields(f); });
    m_groupPanel->setContent([this](GUIWindow& f)
    {
        auto& edit = m_editorController.scenery();
        auto& state = m_editorController.state();
        auto* system = GameWorld::shared()->scenery();
        const auto* group = system ? system->find(state.inGroup() ? state.groupId() : edit.selected) : nullptr;
        if (!group || !group->isGroup())
            return;
        const std::string status = group->station ? (state.inGroup() ? u8"编辑车站" : u8"选中车站") :
            (state.inGroup() ? u8"编辑建筑组" : u8"选中建筑组");
        f.setTitleStyle(BuilderFeedback::color(group->station ? BuilderFeedback::Theme::Station : BuilderFeedback::Theme::Build));
        f.setTitle(status + u8"  ·  " + std::to_string(system->childCount(group->id)) + u8" 件");
        f.addTextInput("groupName", u8"组名", group->name, [system, id = group->id](const std::string& value)
            { system->rename(id, value); });
        if (state.inGroup())
            f.addButton("leave", u8"完成编辑", [this] { leaveGroup(true); }, true);
        else
            f.addButton("enter", u8"进入组", [this, &edit, system, id = group->id]
            {
                closeTools();
                edit.enter(m_editorController.state(), *system, id);
            });
    });
    m_categories->setContent([this](GUIWindow& f) { categories(f); });
    m_camera->setCloseAction([this] { m_cameraOpen = false; });
    m_tools->setContent([this](GUIWindow& f) { tools(f); });
    m_parameters->setContent([this](GUIWindow& f) { parameters(f); });
    m_camera->setContent([this](GUIWindow& f) { camera(f); });
    auto refresh = [this]
    {
        invalidate();
    };
    m_camera->setChangeAction([this] { m_camera->invalidate(); });
    m_groupPanel->setChangeAction(refresh);
    m_categories->setChangeAction(refresh);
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
    m_advancedSelection = m_removeStation = 0;
    m_editorController.hidden = m_cameraOpen = false;
    m_editorController.state() = {};
    m_editorController.scenery() = {};
    std::ifstream preference(groupingPreference());
    std::string mode;
    if (preference >> mode)
        m_editorController.scenery().smartGrouping = mode != "Independent";
    closeTools();
    m_inspectPanel.close();
    m_rail.reset();
}

}
