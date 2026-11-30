#pragma once
#include "2D/GUITitledFrame.h"
#include <array>
namespace tzw
{
class PainterUI
{
  public:
    void fields(GUIWindow& fields);

  private:
    int m_customIndex = 0;
    std::array<vec3, 8> m_custom{};
    std::string m_templateItem = "Block", m_name = "new Item", m_title = "new Item";
};
}
