#include "NewWorldSettingUI.h"
#include "Engine/Engine.h"
#include <cstdio>

namespace tzw
{
void NewWorldSettingUI::fields(GUIWindow& f)
{
    const auto playerData = Engine::shared()->getRootDir() / "Data" / "PlayerData";
    const bool available = WorldStorage::canCreate(playerData, m_name);
    f.addTextInput("name", u8"世界名称", m_name, [this](const std::string& name) { m_name = name; });
    if (!WorldStorage::validName(m_name))
        f.addNote(u8"请填写有效名称，最多 63 字节，末尾不能是空格或句点");
    else if (!available)
        f.addNote(u8"名称不可用，请改名或读取已有世界");
    f.addRadioGroup("terrain",
                    {{"0", u8"平坦世界", [this] { m_worldInfo.m_terrainProceduralType = 0; }},
                     {"1", u8"自然地形", [this] { m_worldInfo.m_terrainProceduralType = 1; }}},
                    std::to_string(m_worldInfo.m_terrainProceduralType));
    f.addButton("create", u8"创建世界",
                [this, playerData]
                {
                    if (!m_onCreate || !WorldStorage::canCreate(playerData, m_name))
                        return;
                    std::snprintf(m_worldInfo.m_gameName, sizeof(m_worldInfo.m_gameName), "%s", m_name.c_str());
                    m_onCreate(m_worldInfo);
                })
        .setEnable(available);
}
}
