#include "VehicleBroswer.h"
#include "Engine/Engine.h"
#include "2D/NotificationSystem.h"
#include "BuildingSystem.h"
#include "GameUISystem.h"
#include <algorithm>
#include <filesystem>
namespace tzw
{
void VehicleBroswer::open()
{
    refreshDir("Vehicles/");
}
void VehicleBroswer::refreshDir(std::string dir)
{
    const std::filesystem::path folder = Engine::shared()->getSavedDataDir() / std::filesystem::u8path(dir);
    m_dir.clear();
    m_files.clear();
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (error)
    {
        NotificationSystem::shared()->push(u8"无法创建载具存档目录", NotificationLevel::Error);
        return;
    }
    m_dir = folder.generic_u8string();
    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
        if (it->is_regular_file(error))
            m_files.push_back(it->path().filename().u8string());
    std::sort(m_files.begin(), m_files.end());
}
void VehicleBroswer::fields(GUIWindow& f)
{
    f.addButton("clear", u8"清空所有载具", [] { BuildingSystem::shared()->removeAll(); });
    f.addTextInput("name", u8"文件名", m_selected, [this](const std::string& value) { m_selected = value; });
    bool valid = !m_dir.empty() && !m_selected.empty() &&
                 std::filesystem::u8path(m_selected).filename() == std::filesystem::u8path(m_selected) &&
                 m_selected != "." && m_selected != "..";
    f.addButton("load", u8"读取",
                [this]
                {
                    if (m_loadCallBack)
                        m_loadCallBack(m_dir + m_selected);
                    GameUISystem::shared()->setIsFileBroswerOpen(false);
                })
        .setEnable(valid && std::find(m_files.begin(), m_files.end(), m_selected) != m_files.end());
    f.addButton("save", u8"保存",
                [this]
                {
                    if (m_saveCallBack)
                        m_saveCallBack(m_dir + m_selected);
                    GameUISystem::shared()->setIsFileBroswerOpen(false);
                })
        .setEnable(valid);
    std::vector<GUIChoice> files;
    for(const auto& name:m_files)files.push_back({name,name,[this,name]{m_selected=name;}});
    f.addList("files",std::move(files),m_selected);
}
}
