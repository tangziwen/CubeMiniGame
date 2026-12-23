#pragma once
#include "2D/GUITitledFrame.h"

namespace tzw
{
namespace BuilderToolbar
{
Button& tool(GUIWindow& bar, int icon, const std::string& name, const std::string& tip,
             std::function<void()> click, bool selected = false);
}
}
