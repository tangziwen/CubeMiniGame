#pragma once
#include "2D/GUITitledFrame.h"
namespace tzw
{
class LoadWorldUI
{
  public:
    void prepare();
    void fields(GUIWindow& fields);
    std::function<void(std::string, bool)> m_onCreate;

  private:
    std::vector<std::pair<std::string, bool>> m_worlds;
};
}
