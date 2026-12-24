#pragma once
#include "2D/GUITitledFrame.h"
#include "CubeGame/GameWorld.h"

namespace tzw
{
class NewWorldSettingUI
{
  public:
    void fields(GUIWindow& fields);
    std::function<void(WorldInfo)> m_onCreate;

  private:
    WorldInfo m_worldInfo;
    std::string m_name = m_worldInfo.m_gameName;
};
}
