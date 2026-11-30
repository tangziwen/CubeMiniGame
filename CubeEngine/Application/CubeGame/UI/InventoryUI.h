#pragma once
#include "2D/GUITitledFrame.h"
namespace tzw
{
struct GameItem;
class InventoryUI
{
  public:
    void fields(GUIWindow& fields);

  private:
    GameItem* m_selected = nullptr;
};
}
