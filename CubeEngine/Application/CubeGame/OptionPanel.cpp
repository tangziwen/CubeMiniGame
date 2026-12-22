#include "OptionPanel.h"
#include "GameUISystem.h"
#include "Base/TranslationMgr.h"
#include "Rendering/GraphicsRenderer.h"
#include <algorithm>
#include <cstdio>

namespace tzw
{
namespace
{
const vec2 Sizes[] = {{640, 480}, {800, 600}, {1024, 768}, {1360, 768}, {1280, 1024}, {1600, 900}, {1920, 1080}};
const char* Languages[] = {"Chinese", "English", "Chinese_Traditional"};
std::string resolution(vec2 size)
{
    return std::to_string(int(size.x)) + " × " + std::to_string(int(size.y));
}
}
void OptionPanel::open()
{
    auto* engine = Engine::shared();
    m_mode = engine->windowMode();
    m_volume = GraphicsRenderer::shared()->renderSettings().sdfgi().volume;
    m_resolution = -1;
    auto size = engine->configuredWindowSize();
    for (int i = 0; i < std::size(Sizes); ++i)
        if (Sizes[i].x == size.x && Sizes[i].y == size.y)
            m_resolution = i;
    for (int i = 0; i < std::size(Languages); ++i)
        if (Languages[i] == TranslationMgr::shared()->getCurrLanguage())
            m_language = i;
}
void OptionPanel::fields(GUIWindow& f)
{
    std::vector<GUIChoice> modes;
    for (auto mode : {WindowMode::Windowed, WindowMode::Borderless, WindowMode::Fullscreen})
    {
        const char* label = mode == WindowMode::Windowed     ? u8"窗口化"
                            : mode == WindowMode::Borderless ? u8"无边框全屏"
                                                             : u8"全屏";
        modes.push_back({std::to_string(int(mode)), label, [this, mode] { m_mode = mode; }});
    }
    f.addRadioGroup("windowMode", std::move(modes), std::to_string(int(m_mode)));
    if (m_mode != WindowMode::Borderless)
    {
        std::vector<GUIChoice> sizes;
        for (int i = 0; i < std::size(Sizes); ++i)
            sizes.push_back({std::to_string(i), resolution(Sizes[i]), [this, i] { m_resolution = i; }});
        f.addDropDown("resolution", u8"分辨率", std::move(sizes), std::to_string(m_resolution),
                      resolution(Engine::shared()->configuredWindowSize()));
    }
    else
        f.addNote(u8"使用桌面分辨率");
    std::vector<GUIChoice> languages;
    for (int i = 0; i < std::size(Languages); ++i)
        languages.push_back({Languages[i], Languages[i], [this, i] { m_language = i; }});
    f.addDropDown("language", u8"语言", std::move(languages), Languages[m_language]);
    auto& settings = GraphicsRenderer::shared()->renderSettings();
    auto toggle = [&](const char* id, bool current, auto setter)
    {
        f.addCheckBox(id, id, current, [&settings, setter](bool enabled) { (settings.*setter)(enabled); });
    };
    using Settings = std::remove_reference_t<decltype(settings)>;
    toggle(u8"全局光照", settings.giEnabled(), &Settings::setGIEnabled);
    f.addDropDown("giMethod", u8"全局光照算法",
                  {{"SSGI", "SSGI", [&settings] { settings.setGIMethod(GIMethod::SSGI); }},
                   {"SDFGI", "SDFGI", [&settings] { settings.setGIMethod(GIMethod::SDFGI); }}},
                  settings.giMethod() == GIMethod::SDFGI ? "SDFGI" : "SSGI");
    if (settings.sdfgiEnabled())
    {
        // Stage grid edits until Save so dragging a slider does not reallocate three volumes every frame.
        f.addNumber("voxelsPerMeter", u8"每米体素数", m_volume.voxelsPerMeter,
                    [this](float v) { m_volume.voxelsPerMeter = std::clamp(v, 0.25f, 16.f); });
        f.addNumber("horizontalRange", u8"水平边长 (m)", m_volume.horizontalRange,
                    [this](float v) { m_volume.horizontalRange = std::clamp(v, 4.f, 256.f); });
        f.addNumber("verticalRange", u8"垂直高度 (m)", m_volume.verticalRange,
                    [this](float v) { m_volume.verticalRange = std::clamp(v, 4.f, 256.f); });
        auto grid = m_volume.gridSize();
        char info[192];
        std::snprintf(info, sizeof(info), u8"%d × %d × %d，%.1f cm/格\n三张体纹理约 %.1f MiB，保存后应用",
                      grid.width, grid.height, grid.width, grid.cellSize * 100.f,
                      grid.width * grid.width * grid.height * 12.0 / (1024 * 1024));
        f.addNote(info);
        if (m_volume.voxelsPerMeter * grid.cellSize > 1.00001f)
            f.addNote(u8"单轴最多 256 格，已降低实际密度。缩小范围可提高精度。");
        auto& gi = settings.sdfgi();
        f.addInteger("raysPerPixel", u8"每采样点射线数", gi.raysPerPixel,
                     [&gi](int v) { gi.raysPerPixel = std::clamp(v, 1, 4); });
        f.addInteger("maxRaySteps", u8"最大追踪步数", gi.maxRaySteps,
                     [&gi](int v) { gi.maxRaySteps = std::clamp(v, 1, 512); });
        f.addNumber("maxRayDistance", u8"追踪距离 (m)", gi.maxRayDistance,
                    [&gi](float v) { gi.maxRayDistance = std::clamp(v, 0.25f, 512.f); });
        f.addSlider("historyWeight", u8"历史权重", gi.historyWeight, 0, 0.99f,
                    [&gi](float v) { gi.historyWeight = v; });
        f.addSlider("giIntensity", u8"间接光强度", gi.intensity, 0, 4, [&gi](float v) { gi.intensity = v; });
    }
    toggle("SSR", settings.ssrEnabled(), &Settings::setSSREnabled);
    toggle("Bloom", settings.bloomEnabled(), &Settings::setBloomEnabled);
    toggle(u8"阴影", settings.shadowsEnabled(), &Settings::setShadowsEnabled);
    toggle(u8"抗锯齿", settings.aaEnabled(), &Settings::setAAEnabled);
    toggle(u8"雾效", settings.fogEnabled(), &Settings::setFogEnabled);
    f.addButton("save", u8"保存设置",
                [this]
                {
                    auto* engine = Engine::shared();
                    auto current = engine->configuredWindowSize();
                    auto size = m_resolution < 0 ? current : Sizes[m_resolution];
                    if (size.x != current.x || size.y != current.y || m_mode != engine->windowMode())
                        engine->changeScreenSetting(int(size.x), int(size.y), m_mode);
                    TranslationMgr::shared()->load(Languages[m_language]);
                    GraphicsRenderer::shared()->renderSettings().sdfgi().volume = m_volume;
                    engine->saveConfig();
                    GameUISystem::shared()->setWindowShow(WindowType::OPTION_MENU, false);
                });
}
}
