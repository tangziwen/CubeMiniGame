#include "GUIChoiceGroup.h"
#include "GUIRadioButton.h"
#include "Event/EventMgr.h"
#include "Font/FontMgr.h"
#include <algorithm>
#include <unordered_set>
namespace tzw
{
Button* GUIChoiceGroup::createItem()
{
    return Button::create(" ", FontMgr::shared()->getSmallFont());
}
Button* GUIRadioGroup::createItem()
{
    return GUIRadioButton::create();
}
int GUIChoiceGroup::selectedIndex() const
{
    auto it =
        std::find_if(m_items.begin(), m_items.end(), [this](const auto& item) { return item.id == m_selected; });
    return it == m_items.end() ? -1 : static_cast<int>(it - m_items.begin());
}
void GUIChoiceGroup::useWindowInput()
{
    m_windowInput = true;
    for (auto& entry : m_buttons)
        EventMgr::shared()->removeNodeEventListener(entry.second);
}
void GUIChoiceGroup::setItems(std::vector<GUIChoice> items)
{
    std::unordered_set<std::string> ids;
    m_items.clear();
    for (auto& item : items)
    {
        if (item.id.empty() || !ids.insert(item.id).second)
            continue;
        auto& button = m_buttons[item.id];
        if (!button)
        {
            button = createItem();
            if (m_windowInput)
                EventMgr::shared()->removeNodeEventListener(button);
            button->setName(item.id);
            button->fitCaptionToFrame();
            button->setOnBtnClicked([this, id = item.id](Button*) { activateItem(id); });
            addChild(button);
        }
        button->setEnable(item.enabled);
        if (item.icon)
            button->setIcon(item.icon, item.uv0, item.uv1);
        else
            button->setIcon(nullptr);
        m_items.push_back(std::move(item));
    }
    for (auto it = m_buttons.begin(); it != m_buttons.end();)
    {
        if (ids.count(it->first))
        {
            ++it;
            continue;
        }
        auto* button = it->second;
        detachChild(button);
        button->setParent(nullptr);
        delete button;
        it = m_buttons.erase(it);
    }
    if (!ids.count(m_selected))
        m_selected = selectsFirstItem() && !m_items.empty() ? m_items.front().id : std::string{};
    updateSelection();
    m_layoutWidth = -1;
    if (!m_windowInput && getContentSize().x > 0)
        setContentSize(getContentSize());
    if (onLayoutChanged)
        onLayoutChanged();
}
void GUIChoiceGroup::activateItem(const std::string& id)
{
    auto it = std::find_if(m_items.begin(), m_items.end(), [&](const auto& item) { return item.id == id; });
    if (it == m_items.end() || !it->enabled)
        return;
    auto callback = it->activate;
    auto changed = m_onSelected;
    setSelected(id);
    if (changed)
        changed();
    if (callback)
        callback();
}
void GUIChoiceGroup::setSelected(std::string id)
{
    if (!m_buttons.count(id))
        id.clear();
    if (m_selected == id)
        return;
    m_selected = std::move(id);
    updateSelection();
}
void GUIChoiceGroup::updateSelection()
{
    for (const auto& item : m_items)
        styleItem(*m_buttons.at(item.id), item, item.id == m_selected);
}
void GUIChoiceGroup::styleItem(Button& button, const GUIChoice& item, bool selected)
{
    button.setCaption(selected && !item.caption.empty() ? "> " + item.caption : item.caption);
    auto color = item.swatch.value_or(selected ? vec4(.10f, .39f, .46f, 1) : vec4(.17f, .21f, .26f, 1));
    auto previous = button.getFrameBG()->getColor();
    if (previous.x != color.x || previous.y != color.y || previous.z != color.z || previous.w != color.w)
        button.getFrameBG()->setColor(color);
    button.getLabel()->setColor(item.enabled ? item.textColor : vec4(.45f, .45f, .45f, 1));
}
void GUIRadioGroup::styleItem(Button& button, const GUIChoice& item, bool selected)
{
    button.setCaption(item.caption);
    static_cast<GUIRadioButton&>(button).setChecked(selected);
}
void GUIChoiceGroup::setCellWidth(float width)
{
    if (m_cellWidth == width)
        return;
    m_cellWidth = width;
    m_layoutWidth = -1;
    if (!m_windowInput && getContentSize().x > 0)
        setContentSize(getContentSize());
    if (onLayoutChanged)
        onLayoutChanged();
}
void GUIChoiceGroup::arrange(float width)
{
    if (m_layoutWidth == width)
        return;
    m_layoutWidth = width;
    m_rowsShown = -1;
    m_layout.arrange(width, 4, std::vector<float>(m_items.size(), m_cellWidth));
}
int GUIChoiceGroup::measureRows(float width)
{
    arrange(width);
    return m_layout.rows;
}
void GUIChoiceGroup::setContentSize(const vec2& size)
{
    auto rows = measureRows(size.x);
    showRows(size.x, 0, rows, 26);
}
void GUIChoiceGroup::showRows(float width, int first, int count, float rowHeight, float bottom)
{
    arrange(width);
    if (m_firstRow == first && m_rowsShown == count && m_rowHeight == rowHeight && m_bottom == bottom)
        return;
    m_firstRow = first;
    m_rowsShown = count;
    m_rowHeight = rowHeight;
    m_bottom = bottom;
    const float gap = std::min(4.f, rowHeight * .5f);
    Drawable2D::setContentSize({width, count * rowHeight});
    for (size_t i = 0; i < m_items.size(); ++i)
    {
        auto* button = m_buttons.at(m_items[i].id);
        const auto& cell = m_layout.cells[i];
        bool visible = cell.row >= first && cell.row < first + count;
        button->setClippedByLayout(!visible);
        if (!visible)
            continue;
        vec2 size(cell.width, rowHeight - gap);
        if (button->getFrameSize().x != size.x || button->getFrameSize().y != size.y)
            button->setContentSize(size);
        button->setPos2D(cell.x, bottom + (count - 1 - cell.row + first) * rowHeight + gap * .5f);
    }
}
Button* GUIChoiceGroup::buttonAt(vec2 pos) const
{
    for (const auto& item : m_items)
    {
        auto* button = m_buttons.at(item.id);
        if (button->getIsVisible() && button->getFrameBG()->isInTheRect(pos))
            return button;
    }
    return nullptr;
}
}
