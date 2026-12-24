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
    for (const std::string folder : {"Save", "AutoSave", "Backup"})
    {
        std::error_code error;
        const auto parent = Engine::shared()->getSavedDataDir() / folder;
        const bool automatic = folder == "AutoSave";
        const char* label = automatic ? u8"自动保存" : folder == "Backup" ? u8"手动备份" : u8"手动保存";
        for (std::filesystem::directory_iterator it(parent, error), end; !error && it != end; it.increment(error))
        {
            std::error_code entryError;
            if (!it->is_directory(entryError))
                continue;
            auto path = automatic ? WorldStorage::latest(it->path()) : it->path();
            if (!path.empty() && std::filesystem::is_regular_file(path / "meta.json", entryError))
                m_worlds.push_back({it->path().filename().u8string(), path, label});
        }
    }
    std::stable_sort(m_worlds.begin(), m_worlds.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
}
void LoadWorldUI::fields(GUIWindow& f)
{
    if (m_worlds.empty())
        f.addNote(u8"没有已保存的世界");
    std::vector<GUIChoice> worlds;
    for (const auto& world : m_worlds)
        worlds.push_back({world.path.generic_u8string(), world.name + u8" · " + world.label, [this, world]
                          {
                              if (m_onCreate)
                                  m_onCreate(world.name, world.path);
                          }});
    f.addList("worlds", std::move(worlds));
}
}
