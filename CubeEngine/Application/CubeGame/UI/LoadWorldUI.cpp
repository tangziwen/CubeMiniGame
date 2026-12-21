#include "LoadWorldUI.h"
#include "Engine/Engine.h"
#include <algorithm>
#include <filesystem>

namespace tzw
{
void LoadWorldUI::prepare()
{
    m_worlds.clear();
    std::error_code error;
    const std::filesystem::path saveDir = Engine::shared()->getRootDir() / "Data/PlayerData/Save";
    for (std::filesystem::directory_iterator it(saveDir, error), end; !error && it != end;
         it.increment(error))
        if (it->is_directory(error) && std::filesystem::is_regular_file(it->path() / "meta.json", error))
            m_worlds.push_back(it->path().filename().u8string());
    std::sort(m_worlds.begin(), m_worlds.end());
}
void LoadWorldUI::fields(GUIWindow& f)
{
    if (m_worlds.empty())
        f.addNote(u8"没有已保存的世界");
    std::vector<GUIChoice> worlds;
    for (const auto& world : m_worlds)
        worlds.push_back({world, world, [this, world]
                          {
                              if (m_onCreate)
                                  m_onCreate(world);
                          }});
    f.addList("worlds", std::move(worlds));
}
}
