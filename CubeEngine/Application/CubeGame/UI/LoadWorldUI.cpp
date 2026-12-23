#include "LoadWorldUI.h"
#include "CubeGame/WorldStorage.h"
#include "Engine/Engine.h"
#include <algorithm>
#include <filesystem>

namespace tzw
{
void LoadWorldUI::prepare()
{
    m_worlds.clear();
    for (bool automatic : {false, true})
    {
        std::error_code error;
        const auto parent = Engine::shared()->getRootDir() / "Data" / "PlayerData" / (automatic ? "AutoSave" : "Save");
        for (std::filesystem::directory_iterator it(parent, error), end; !error && it != end; it.increment(error))
        {
            std::error_code entryError;
            if (!it->is_directory(entryError))
                continue;
            auto path = automatic ? WorldStorage::latest(it->path()) : it->path();
            if (!path.empty() && std::filesystem::is_regular_file(path / "meta.json", entryError))
                m_worlds.emplace_back(it->path().filename().u8string(), automatic);
        }
    }
    std::sort(m_worlds.begin(), m_worlds.end());
}
void LoadWorldUI::fields(GUIWindow& f)
{
    if (m_worlds.empty())
        f.addNote(u8"没有已保存的世界");
    std::vector<GUIChoice> worlds;
    for (const auto& world : m_worlds)
        worlds.push_back({(world.second ? "auto/" : "save/") + world.first,
                          world.first + (world.second ? u8" · 自动保存" : u8" · 手动保存"), [this, world]
                          {
                              if (m_onCreate)
                                  m_onCreate(world.first, world.second);
                          }});
    f.addList("worlds", std::move(worlds));
}
}
