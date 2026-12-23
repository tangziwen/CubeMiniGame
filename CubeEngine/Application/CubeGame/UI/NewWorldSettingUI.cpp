#include "NewWorldSettingUI.h"
#include <cstdio>

namespace tzw
{
void NewWorldSettingUI::fields(GUIWindow& f)
{
    f.addTextInput("name", u8"世界名称", m_worldInfo.m_gameName,
                   [this](const std::string& name)
                   {
                       if (name.size() < sizeof(m_worldInfo.m_gameName))
                           std::snprintf(m_worldInfo.m_gameName, sizeof(m_worldInfo.m_gameName), "%s",
                                         name.c_str());
                   });
    f.addRadioGroup("terrain",
                    {{"0", u8"平坦世界", [this] { m_worldInfo.m_terrainProceduralType = 0; }},
                     {"1", u8"自然地形", [this] { m_worldInfo.m_terrainProceduralType = 1; }}},
                    std::to_string(m_worldInfo.m_terrainProceduralType));
    f.addButton("create", u8"创建世界",
                [this]
                {
                    if (m_onCreate)
                        m_onCreate(m_worldInfo);
                })
        .setEnable(WorldStorage::validName(m_worldInfo.m_gameName));
}
}
