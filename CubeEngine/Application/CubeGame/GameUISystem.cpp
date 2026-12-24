#include "2D/GUIWindowMgr.h"
#include "GameUISystem.h"

#include "EngineSrc/CubeEngine.h"
#include "CubeGame/GameWorld.h"
#include "EngineSrc/Game/EditorCamera.h"
#include "EngineSrc/Game/FPSCamera.h"
#include "EngineSrc/Game/OrbitCamera.h"
#include "Game/ConsolePanel.h"
#include "Rendering/GraphicsRenderer.h"
#include "Event/EventMgr.h"
#include "Technique/MaterialPool.h"
#include "3D/Sky.h"
#include "Utility/math/TbaseMath.h"
#include "BuildingSystem.h"
#include <algorithm>
#include <cmath>
#include <cstring>

#include "UIHelper.h"

#include "VehicleBroswer.h"
#include "Base/TranslationMgr.h"
#include "LoadingUI.h"
#include "GameState.h"
#include "Base/TimerMgr.h"
#include "Engine/WorkerThreadSystem.h"
#include "UI/KeyMapper.h"
#include "UI/LoadWorldUI.h"
#include "UI/NewWorldSettingUI.h"
#include "UI/PainterUI.h"
#include "UI/InventoryUI.h"
#include "2D/NotificationSystem.h"
#include "UI/EditorPanel.h"
#include "UI/BuilderToolbar.h"

namespace tzw
{

GameUISystem::GameUISystem() = default;

void GameUISystem::init()
{
    setStandaloneEventPriority(110);
    EventMgr::shared()->addStandaloneEventListener(this);
    m_entry = GUIWindow::create("Tiny Builder", {240, 260}, GUIDock::Center, 1100);
    m_toolbar = GUIWindow::createToolbar({{1,1}, {1,1}, {-14,-14}}, {58,54}, 1035);
    m_dialog = dialogFor(WindowType::MainMenu);
    m_loading = GUIWindow::create(u8"加载中", {320, 100}, GUIDock::Center, 1300);
    m_keyPrompt = GUIWindow::create(u8"绑定按键", {260, 85}, GUIDock::Center, 1290);
    m_avatar = GUIWindow::create(u8"漫步", {360, 75}, GUIDock::TopLeft, 1030);
    m_fileBrowser = new VehicleBroswer();
    m_NewWorldSettingUI = new NewWorldSettingUI();
    m_loadWorldUI = new LoadWorldUI();
    m_inventoryUI = new InventoryUI();
    m_painterUI = new PainterUI();
    m_editorPanel = new EditorPanel();
    m_NewWorldSettingUI->m_onCreate = [this](WorldInfo info)
    {
        if (LoadingUI::shared()->isVisible())
            return;
        LoadingUI::shared()->show();
        TimerMgr::shared()->addTimer(new Timer(
            [this, info]
            {
                closeAllOpenedWindow();
                GameWorld::shared()->startGame(info);
                WorkerThreadSystem::shared()->pushMainThreadOrder(WorkerJob([] { LoadingUI::shared()->hide(); }));
            },
            0.1f));
    };
    m_loadWorldUI->m_onCreate = [this](std::string name, bool automatic)
    {
        if (LoadingUI::shared()->isVisible())
            return;
        LoadingUI::shared()->show();
        TimerMgr::shared()->addTimer(new Timer(
            [this, name, automatic]
            {
                closeAllOpenedWindow();
                GameWorld::shared()->loadGame(name, automatic);
                WorkerThreadSystem::shared()->pushMainThreadOrder(WorkerJob([] { LoadingUI::shared()->hide(); }));
            },
            0.1f));
    };
    GameState::shared()->onPlayerModeChanged = [this](PlayerMode mode)
    {
        if (mode != PlayerMode::Builder)
            m_editorPanel->leaveGroup(false);
        refreshCursorAndCrosshair();
    };
    m_fileBrowser->m_saveCallBack = [](std::string name)
    {
        BuildingSystem::shared()->dumpVehicle(name);
    };
    m_fileBrowser->m_loadCallBack = [](std::string name)
    {
        BuildingSystem::shared()->loadVehicle(name);
    };
    buildEntryMenu();
    BuilderToolbar::tool(*m_toolbar, 7, u8"镜头", u8"切换镜头与边缘滚动 · H 隐藏界面",
                         [this] { m_editorPanel->toggleCamera(); });
    BuilderToolbar::tool(*m_toolbar, 32, u8"漫步", u8"以画面中心为落脚点进入场景",
                         [this]
                         {
                             auto* player = GameWorld::shared()->getPlayer();
                             if (player && !player->visitLayout())
                                 NotificationSystem::shared()->push(u8"请将画面中心对准可以落脚的地面",
                                                                    NotificationLevel::Warning);
                         });
    BuilderToolbar::tool(*m_toolbar, 33, u8"背包", u8"打开物品与资源", [this] { setWindowShow(WindowType::INVENTORY, true); });
    BuilderToolbar::tool(*m_toolbar, 34, u8"菜单", u8"保存、设置与退出", [this] { openMainMenu(); });
    m_graphCanvas.selectionChanged = [this]
    {
        m_dialog->invalidate();
    };
    m_avatar->addNote(u8"WASD 漫步 · 鼠标环顾 · Esc 或右键返回建造");
    m_loadingStatus = &m_loading->addLabel("status", LoadingUI::shared()->getTipsInfo());
    m_keyPrompt->addNote(u8"按一个键绑定，Esc 取消");
    m_loading->setModal(true);
    m_keyPrompt->setModal(true);
}

void GameUISystem::buildEntryMenu()
{
    m_entry->addButton("new", TRC(u8"创建世界"), [this] { setWindowShow(WindowType::NEW_WORLD_SETTING, true); });
    m_entry->addButton("load", TRC(u8"读取世界"), [this] { setWindowShow(WindowType::LOAD_WORLD, true); });
    m_entry->addButton("options", TRC(u8"选项"), [this] { setWindowShow(WindowType::OPTION_MENU, true); });
    m_entry->addButton("help", TRC(u8"帮助"), [this] { setWindowShow(WindowType::HELP_PAGE, true); });
    m_entry->addButton("exit", TRC(u8"退出"),
                       []
                       {
                           TranslationMgr::shared()->dump();
                           std::exit(0);
                       });
}

void GameUISystem::onFrameUpdate(float delta)
{
    auto* world = GameWorld::shared();
    bool running = world->getCurrentState() == GAME_STATE_RUNNING;
    bool builder = running && GameState::shared()->getPlayerMode() == PlayerMode::Builder;
    bool loading = LoadingUI::shared()->isVisible();
    bool binding = KeyMapper::shared()->isOpen();
    if (binding)
        m_dialog->invalidate();
    bool menu = isNeedShowWindow();
    bool unobstructed = !menu && !loading && !binding;
    m_entry->update(world->getCurrentState() == GAME_STATE_MAIN_MENU && unobstructed);
    m_toolbar->update(builder && unobstructed && !m_editorPanel->hidden());
    m_editorPanel->updateUI(builder && unobstructed);
    m_avatar->update(running && !builder && unobstructed);
    if (menu && (m_windows.back() == WindowType::WORLD_SETTING || m_windows.back() == WindowType::Console))
    {
        m_liveElapsed += delta;
        if (m_liveElapsed >= 0.25f)
        {
            m_liveElapsed = 0;
            m_dialog->invalidate();
        }
    }
    GameNodeEditor* graph = nullptr;
    if (menu && m_windows.back() == WindowType::NODE_EDITOR && !loading && !binding && m_currControlPart &&
        m_currControlPart->m_parent && m_currControlPart->m_parent->getVehicle())
        graph = m_currControlPart->m_parent->getVehicle()->getEditor();
    GUISplitLayout panes{};
    if (graph)
    {
        panes = splitForInspector(Engine::shared()->winSize(), 330, {390, 480}, 10);
        m_dialog->setDock(panes.stacked ? GUIDock::BottomRight : GUIDock::TopRight);
        m_dialog->setPreferredSize(panes.detail.size);
    }
    m_graphCanvas.update(graph, panes.main);
    m_dialog->update(menu && !loading && !binding);
    m_keyPrompt->update(binding && !loading);
    if (loading)
        m_loadingStatus->setString(LoadingUI::shared()->getTipsInfo());
    m_loading->update(loading);
    FPSCamera::setInputBlocked(true);
    OrbitCamera::setInputBlocked(true);
    EditorCamera::setInputBlocked(!builder || !unobstructed || (GUIWindowMgr::shared()->focusedText() != nullptr));
    EditorCamera::setMouseInputBlocked(!builder || !unobstructed || GUIWindowMgr::shared()->hasPointerCapture() ||
                                       GUIWindowMgr::shared()->coversScreenPoint(Engine::shared()->getMousePos()));
    if (running && m_preAnyShow != isAnyShow())
        refreshCursorAndCrosshair();
}

void GameUISystem::windowFields(WindowType type, GUIWindow& f)
{
    switch (type)
    {
    case WindowType::NEW_WORLD_SETTING:
        m_NewWorldSettingUI->fields(f);
        break;
    case WindowType::LOAD_WORLD:
        m_loadWorldUI->fields(f);
        break;
    case WindowType::OPTION_MENU:
        m_option.fields(f);
        break;
    case WindowType::INVENTORY:
        m_inventoryUI->fields(f);
        break;
    case WindowType::VEHICLE_FILE_BROWSER:
        m_fileBrowser->fields(f);
        break;
    case WindowType::PAINTER:
        m_painterUI->fields(f);
        break;
    case WindowType::ATTRIBUTE_WINDOW:
        if (m_curInspectPart)
            m_curInspectPart->inspectFields(f);
        break;
    case WindowType::NODE_EDITOR:
        if (m_currControlPart && m_currControlPart->m_parent && m_currControlPart->m_parent->getVehicle())
            m_currControlPart->m_parent->getVehicle()->getEditor()->fields(f);
        break;
    case WindowType::RESUME_MENU:
        f.addButton("resume", TRC(u8"继续"), [this] { closeAllOpenedWindow(); });
        f.addButton("save", TRC(u8"保存世界"),
                    [this]
                    {
                        if (GameWorld::shared()->saveGame())
                            closeAllOpenedWindow();
                    });
        f.addButton("inventory", u8"背包", [this] { setWindowShow(WindowType::INVENTORY, true); });
        f.addButton("vehicles", u8"载具存取", [this] { setWindowShow(WindowType::VEHICLE_FILE_BROWSER, true); });
        f.addButton("paint", u8"喷漆", [this] { setWindowShow(WindowType::PAINTER, true); });
        f.addButton("giDebug", u8"光照调试", [this] { setWindowShow(WindowType::QUICK_DEBUG, true); });
        f.addButton("world", TRC(u8"世界设置"), [this] { setWindowShow(WindowType::WORLD_SETTING, true); });
        f.addButton("options", TRC(u8"选项"), [this] { setWindowShow(WindowType::OPTION_MENU, true); });
        f.addButton("help", TRC(u8"帮助"), [this] { setWindowShow(WindowType::HELP_PAGE, true); });
        f.addButton("console", u8"控制台", [this] { setWindowShow(WindowType::Console, true); });
        f.addButton("about", TRC(u8"关于"), [this] { setWindowShow(WindowType::ABOUT, true); });
        f.addButton("exit", u8"退出游戏", [this] { setWindowShow(WindowType::CONFIRM_EXIT, true); });
        break;
    case WindowType::CONFIRM_EXIT:
    {
        auto quit = []
        {
            TranslationMgr::shared()->dump();
            std::exit(0);
        };
        f.addNote(u8"退出前要保存当前世界吗？");
        f.addButton("saveExit", u8"保存并退出", [quit]
        {
            if (GameWorld::shared()->saveGame())
                quit();
        });
        f.addButton("back", u8"返回游戏", [this] { closeAllOpenedWindow(); });
        f.addButton("discard", u8"不保存，直接退出", quit);
        break;
    }
    case WindowType::HELP_PAGE:
        f.addNote(u8"镜头与建造");
        f.addNote(u8"中键平移 · 右键拖动旋转 · 滚轮缩放");
        f.addNote(u8"左键放置 · 右键收起 · Esc 返回");
        f.addNote(u8"T 旋转 · Shift 自由放置");
        f.addNote(u8"C 复制 · B 拆除 · 双击进入建筑组");
        f.addNote(u8"让第一列车跑起来");
        f.addNote(u8"1. 建造 / 车站构件 / 单轨侧式月台");
        f.addNote(u8"放置两座月台，间隔留够一列车。");
        f.addNote(u8"2. 铁路 / 铺轨，连接两站轨道端点。");
        f.addNote(u8"3. 在线路面板创建线路，点编辑。");
        f.addNote(u8"依次点两站旁的加号，再点完成编辑。");
        f.addNote(u8"4. 在列车面板创建列车并分配线路。");
        f.addNote(u8"悬停图标查看名称 · H 隐藏界面");
        break;
    case WindowType::ABOUT:
        f.addNote("Cube-Engine By Tzw.\ntzwtangziwen@163.com\nhttps://github.com/tangziwen/Cube-Engine");
        break;
    case WindowType::Console:
    {
        auto* console = ConsolePanel::shared();
        auto execute = [this, console](const std::string& command)
        {
            if (!command.empty())
                console->ExecCommand(command.c_str());
            m_command.clear();
            m_dialog->invalidate();
            m_dialog->resetScroll();
        };
        auto& command = f.addTextInput("command", u8"命令", m_command,
                                       [this](const std::string& value) { m_command = value; });
        command.editKey = [console, execute](int key, std::string& draft)
        {
            if (key == TZW_KEY_ENTER || key == TZW_KEY_KP_ENTER)
            {
                execute(draft);
                draft.clear();
                return true;
            }
            if (key == TZW_KEY_UP || key == TZW_KEY_DOWN)
            {
                auto& pos = console->HistoryPos;
                if (key == TZW_KEY_UP && console->History.Size)
                    pos = pos < 0 ? console->History.Size - 1 : (std::max)(0, pos - 1);
                if (key == TZW_KEY_DOWN && pos >= 0 && ++pos >= console->History.Size)
                    pos = -1;
                draft = pos < 0 ? "" : console->History[pos];
                return true;
            }
            if (key != TZW_KEY_TAB)
                return false;
            auto start = draft.find_last_of(" ,;\t");
            start = start == std::string::npos ? 0 : start + 1;
            auto prefix = draft.substr(start);
            std::string completion;
            for (auto candidate : console->Commands)
            {
                if (ConsolePanel::Strnicmp(candidate, prefix.c_str(), int(prefix.size())) != 0)
                    continue;
                if (completion.empty())
                    completion = candidate;
                else
                    completion.resize(std::mismatch(completion.begin(), completion.end(), candidate,
                                                    candidate + std::strlen(candidate))
                                          .first -
                                      completion.begin());
            }
            if (completion.size() > prefix.size())
                draft.replace(start, prefix.size(), completion);
            return true;
        };
        f.flow(85);
        f.addButton("execute", u8"执行", [this, execute] { execute(m_command); });
        f.addButton("clear", u8"清空日志", [console] { console->ClearLog(); });
        f.addButton("copy", u8"复制日志",
                    [console]
                    {
                        std::string log;
                        for (auto line : console->Items)
                        {
                            log += line;
                            log += '\n';
                        }
                        Engine::shared()->setClipboardText(log);
                    });
        f.addButton("recent", u8"最新日志", [this] { m_dialog->resetScroll(); });
        f.stack();
        for (int i = console->Items.Size - 1; i >= 0; --i)
            f.addNote(console->Items[i]);
        break;
    }
    case WindowType::WORLD_SETTING:
    {
        auto* light = g_GetCurrScene()->getDirectionLight();
        f.addSlider("time", u8"太阳时间", light->getTime(), 0, 24,
                    [light](float v) { light->setTimeAndLongitude(v, light->longitude()); });
        f.addSlider("longitude", u8"太阳经度", TbaseMath::Radius2Ang(light->longitude()), 0, 360,
                    [light](float v) { light->setTimeAndLongitude(light->getTime(), TbaseMath::Ang2Radius(v)); });
        f.addSlider("sun", u8"日照强度", light->intensity(), 0, 50, [light](float v) { light->setIntensity(v); });
        const char* rates[] = {"Constant", "24X", "30X", "48X", "72X", "120X", "180X", "240X", "340X"};
        f.addSlider(
            "rate", std::string(u8"时间流速   ") + rates[std::clamp(light->getElapseLevel(), 0, 8)],
            float(light->getElapseLevel()), 0, 8, [light](float v) { light->setElapseLevel(int(std::round(v))); },
            0);
        auto* fog = MaterialPool::shared()->getMaterialByName("GlobalFog");
        if (fog)
        {
            if (!GraphicsRenderer::shared()->renderSettings().fogEnabled())
                f.addNote(u8"雾效已关闭，可在选项中开启");
            else
                f.addNote(u8"雾从建造焦点或漫游视点算起");
            static const struct { const char* key; const char* label; } controls[] = {
                {"fog_near", u8"起雾距离 (m)"},
                {"fog_half_distance", u8"透光减半距离 (m)"},
                {"fog_base_height", u8"雾层基准高度 (m)"},
                {"fog_half_height", u8"密度减半高度 (m)"}
            };
            for (const auto& control : controls)
            {
                const auto* var = fog->get(control.key);
                if (var && var->type == TechniqueVar::Type::Float)
                    f.addSlider(std::string("fog/") + control.key, control.label, var->data.rawData.f,
                                var->data.f_min, var->data.f_max,
                                [fog, name = control.key](float v) { fog->setVar(name, v); }, 0);
            }
            f.addButton("resetFog", u8"恢复默认雾效", [fog]
            {
                for (const auto& control : controls)
                    if (const auto* value = fog->getMaterial()->getShadingParams()->findVar(control.key))
                        fog->setVar(control.key, *value);
            });
        }
        break;
    }
    case WindowType::QUICK_DEBUG:
    {
        auto& settings = GraphicsRenderer::shared()->renderSettings();
        auto& gi = settings.sdfgi();
        using View = SDFGIDebugView;
        std::vector<GUIChoice> choices;
        auto addView = [&](View view, const char* label)
        {
            choices.push_back({std::to_string(int(view)), label, [&settings, view]
            {
                if (view != View::None)
                {
                    settings.setGIEnabled(true);
                    settings.setGIMethod(GIMethod::SDFGI);
                }
                settings.sdfgi().debugView = view;
            }});
        };
        addView(View::None, u8"正常渲染");
        addView(View::DistanceXZ, u8"距离场 · 水平切片 XZ");
        addView(View::DistanceXY, u8"距离场 · 垂直切片 XY");
        addView(View::VoxelCells, u8"体素方格");
        addView(View::Surface, u8"体素表面颜色");
        addView(View::Normal, u8"体素法线");
        addView(View::Lighting, u8"体素直接光");
        addView(View::Steps, u8"射线步数");
        addView(View::Indirect, u8"仅间接光");
        f.addDropDown("sdfgiView", "SDFGI", std::move(choices),
                      std::to_string(int(settings.sdfgiEnabled() ? gi.debugView : View::None)));
        f.addSlider("slice", u8"切片位置 (%)", gi.slice * 100, 0, 100, [&gi](float v) { gi.slice = v * 0.01f; }, 0);
        f.addNote(u8"白色为表面，蓝色为正距，橙色为负距");
        f.addSlider("bounce", u8"间接光强度", gi.intensity, 0, 4, [&gi](float v) { gi.intensity = v; });
        f.addCheckBox("freeze", u8"冻结体素，移动相机观察", gi.freeze, [&gi](bool v) { gi.freeze = v; });
        f.addButton("clearGI", u8"重新扫描", [&gi] { ++gi.resetIndex; });
        auto* ambient = g_GetCurrScene()->getAmbient();
        f.addSlider("ibl", "IBL", ambient->intensity(), 0, 5, [ambient](float v) { ambient->setIntensity(v); });
        break;
    }
    default:
        break;
    }
}

void GameUISystem::show()
{
    setVisible(true);
}

void GameUISystem::hide()
{
    setVisible(false);
    closeAllOpenedWindow();
    if (GameWorld::shared()->getCurrentState() == GAME_STATE_RUNNING)
        refreshCursorAndCrosshair();
}

void GameUISystem::toggle()
{

    if (isVisible())
    {
        hide();
    }
    else
    {
        show();
    }
}

bool GameUISystem::isVisible() const
{
    return m_isVisible;
}

void GameUISystem::setVisible(bool val)
{
    m_isVisible = val;
}

void GameUISystem::openNodeEditor(GamePart* part)
{
    setWindowShow(WindowType::NODE_EDITOR, true);
    m_currControlPart = part;
}

void GameUISystem::setIsShowNodeEditor(bool isShow)
{
    setWindowShow(WindowType::NODE_EDITOR, isShow);
}

void GameUISystem::setIsShowAssetEditor(bool isShow)
{
    // m_isOpenAssetEditor = true;
    // m_currOpenWindowSet.insert(WindowType::INVENTORY);
    setWindowShow(WindowType::INVENTORY, isShow);
}

void GameUISystem::popFloatTips(std::string floatString)
{
    UIHelper::shared()->showFloatTips(floatString);
}

void GameUISystem::closeAllOpenedWindow()
{
    m_windows.clear();
}

bool GameUISystem::isNeedShowWindow()
{
    return !m_windows.empty();
}

bool GameUISystem::isAnyShow()
{
    return isVisible() || isNeedShowWindow() || GameState::shared()->getPlayerMode() == PlayerMode::Builder;
}

void GameUISystem::setIsFileBroswerOpen(bool isOpen)
{
    setWindowShow(WindowType::VEHICLE_FILE_BROWSER, isOpen);
}

bool GameUISystem::isOpenAssetEditor() const
{
    return getWindowIsShow(WindowType::INVENTORY);
}

void GameUISystem::closeCurrentWindow()
{
    if (!m_windows.empty())
    {
        setWindowShow(m_windows.back(), false);
    }
    else
    {
        //
        setWindowShow(WindowType::RESUME_MENU, true);
    }
}

void GameUISystem::refreshCursorAndCrosshair()
{
    if (GameWorld::shared()->getCurrentState() == GAME_STATE_MAIN_MENU)
        return;
    bool anyShow = isAnyShow();
    Engine::shared()->setUnlimitedCursor(!anyShow);
    if (m_crossHair)
    {
        m_crossHair->setIsVisible(false);
    }
    if (m_crossHairTipsInfo)
        m_crossHairTipsInfo->setIsVisible(false);
    m_preAnyShow = anyShow;
}

GUIWindow* GameUISystem::dialogFor(WindowType page)
{
    auto& dialog = m_dialogs[page];
    if (!dialog)
    {
        const char* titles[] = {u8"背包", u8"节点编辑器", u8"载具",     u8"游戏菜单", u8"帮助",     u8"部件属性",
                                u8"喷漆", u8"主菜单",     u8"设置",     u8"光照调试",     u8"世界设置", u8"玩家",
                                u8"关于", u8"控制台",     u8"创建世界", u8"读取世界", u8"退出游戏"};
        dialog = GUIWindow::create(titles[static_cast<size_t>(page)], {390, 480}, GUIDock::Center, 1200);
        dialog->setModal(page != WindowType::NODE_EDITOR);
        dialog->setContent([this, page](GUIWindow& window) { windowFields(page, window); });
        dialog->setChangeAction(
            [this, window = dialog]
            {
                window->invalidate();
                m_graphCanvas.invalidate();
            });
        dialog->setCloseAction([this] { closeCurrentWindow(); });
    }
    return dialog;
}

void GameUISystem::setWindowShow(WindowType type, bool isShow)
{
    auto it = std::find(m_windows.begin(), m_windows.end(), type);
    if (it != m_windows.end())
        m_windows.erase(it);
    if (isShow)
    {
        m_windows.push_back(type);
        if (type == WindowType::OPTION_MENU)
            m_option.open();
        if (type == WindowType::LOAD_WORLD)
            m_loadWorldUI->prepare();
        if (type == WindowType::VEHICLE_FILE_BROWSER)
            m_fileBrowser->open();
    }
    m_dialog->update(false);
    if (!m_windows.empty())
    {
        m_dialog = dialogFor(m_windows.back());
        m_dialog->invalidate();
    }
    if (type == WindowType::OPTION_MENU && !isShow)
        buildEntryMenu();
    m_dialog->resetScroll();
}

bool GameUISystem::getWindowIsShow(WindowType type) const
{
    return std::find(m_windows.begin(), m_windows.end(), type) != m_windows.end();
}

void GameUISystem::openInspectWindow(GamePart* part)
{
    setWindowShow(WindowType::ATTRIBUTE_WINDOW, true);
    m_curInspectPart = part;
}

void GameUISystem::setPainterShow(bool isShow)
{
    setWindowShow(WindowType::PAINTER, isShow);
}

void GameUISystem::openMainMenu()
{
    setWindowShow(WindowType::RESUME_MENU, true);
}

void GameUISystem::setIsNeedShowCrossHair(bool isNeedShow)
{
    m_isNeedShowCrossHair = isNeedShow;
}

LabelNew* GameUISystem::getCrossHairTipsInfo() const
{
    return m_crossHairTipsInfo;
}

void GameUISystem::initInGame()
{
    m_editorPanel->prepare();
    m_crossHair = Sprite::create("UITexture/cross_hair.png");

    auto size = m_crossHair->getContentSize();

    m_crossHair->setPos2D(Engine::shared()->windowWidth() / 2 - size.x / 2,
                          Engine::shared()->windowHeight() / 2 - size.y / 2);
    m_crossHair->setColor(vec4(1, 0.8, 0, 1));
    GameWorld::shared()->getMainRoot()->addChild(m_crossHair);
    m_crossHairTipsInfo = LabelNew::create(TRC("No Tips"));
    GameWorld::shared()->getMainRoot()->addChild(m_crossHairTipsInfo);
    m_crossHairTipsInfo->setIsVisible(false);
    m_crossHairTipsInfo->setPos2D(Engine::shared()->windowWidth() / 2 - size.x / 2,
                                  Engine::shared()->windowHeight() / 2 - size.y / 2 - 35);
    // m_crossHair->addChild(m_crossHairTipsInfo);
}
} // namespace tzw
