#pragma once
#include "2D/GUITitledFrame.h"
namespace tzw
{
class VehicleBroswer
{
  public:
    void fields(GUIWindow& fields);
    void refreshDir(std::string dir);
    void open();
    std::function<void(std::string)> m_saveCallBack, m_loadCallBack;

  private:
    std::vector<std::string> m_files;
    std::string m_dir = "./Data/PlayerData/Vehicles/", m_selected;
};
}
