#include "OptionPanel.h"
#include "GameUISystem.h"
#include "Base/TranslationMgr.h"
#include "Rendering/GraphicsRenderer.h"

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
    toggle("SSGI", settings.ssgiEnabled(), &Settings::setSSGIEnabled);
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
                    engine->saveConfig();
                    GameUISystem::shared()->setWindowShow(WindowType::OPTION_MENU, false);
                });
}
}
