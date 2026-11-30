#include "InventoryUI.h"
#include "CubeGame/GameItemMgr.h"
#include <cstdio>

namespace tzw
{
void InventoryUI::fields(GUIWindow& f)
{
    if (m_selected)
    {
        f.addNote(m_selected->m_desc);
        f.addNote(m_selected->m_description);
        const auto size = m_selected->m_physicsInfo.size;
        char dimensions[80];
        std::snprintf(dimensions, sizeof(dimensions), u8"尺寸   %.2f × %.2f × %.2f", size.x, size.y, size.z);
        f.addNote(dimensions);
    }
    std::vector<GUIChoice> items;
    for (auto* item : GameItemMgr::shared()->getItemList())
    {
        GUIChoice choice{item->m_name, item->m_desc, [this, item] { m_selected = item; }};
        choice.icon = item->m_thumbNail ? item->m_thumbNail->getTexture() : item->m_texture;
        items.push_back(std::move(choice));
    }
    f.addGrid("inventory", std::move(items), 110, m_selected ? m_selected->m_name : std::string{});
}
}
