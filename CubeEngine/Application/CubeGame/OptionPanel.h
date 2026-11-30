#pragma once
#include "2D/GUITitledFrame.h"
#include "Engine/Engine.h"

namespace tzw
{
class OptionPanel
{
  public:
    void fields(GUIWindow& fields);
    void open();

  private:
    int m_resolution = -1, m_language = 0;
    WindowMode m_mode = WindowMode::Windowed;
};
}
