#include "GUIListView.h"
#include "GUIStyleMgr.h"
#include "Event/EventMgr.h"
#include <algorithm>

namespace tzw
{
GUIListView* GUIListView::create(vec2 size)
{
    auto* list = create();
    list->m_background = GUIFrame::create(GUIStyleMgr::shared()->defaultPalette()->backGroundColor, size);
    list->m_background->setLocalPriority(-1);
    list->addChild(list->m_background);
    list->m_previous = Button::create("<");
    list->m_next = Button::create(">");
    list->m_background->addChild(list->m_previous);
    list->m_background->addChild(list->m_next);
    list->m_previous->setOnBtnClicked([list](Button*) { list->prevPage(); });
    list->m_next->setOnBtnClicked([list](Button*) { list->nextPage(); });
    list->setContentSize(size);
    list->setIsSwallow(true);
    EventMgr::shared()->addNodeEventPriorityListener(list, list);
    return list;
}
GUIListView::~GUIListView()
{
    if (m_background)
        EventMgr::shared()->removeNodeEventListener(this);
}
void GUIListView::addItem(GUIListViewItem* item)
{
    if (item)
        m_entries.push_back(item);
}
GUIListViewItem* GUIListView::add(std::string name, std::function<void(GUIListViewItem*)> callback)
{
    auto& item = m_ownedEntries.emplace_back(std::make_unique<GUIListViewItem>());
    item->m_str = std::move(name);
    item->m_cb = std::move(callback);
    addItem(item.get());
    return item.get();
}
void GUIListView::updateForPage()
{
    if (m_entries.empty())
        return;
    std::vector<GUIChoice> choices;
    for (auto* item : m_entries)
        choices.push_back({std::to_string(choices.size()), item->m_str, [item]
                           {
                               auto click = item->m_cb;
                               if (click)
                                   click(item);
                           }});
    setItems(std::move(choices));
}
void GUIListView::finalize()
{
    updateForPage();
    if (!items().empty())
        setSelected(items().front().id);
}
void GUIListView::setContentSize(const vec2& size)
{
    if (!m_background)
    {
        GUIChoiceGroup::setContentSize(size);
        return;
    }
    constexpr float footer = 29;
    const float bar = std::min(footer, size.y);
    const float buttonSize = std::max(0.f, std::min({25.f, size.x * .5f - 2, bar - 4}));
    const int last = std::max(0, (static_cast<int>(items().size()) - 1) / PageSize);
    m_page = std::clamp(m_page, 0, last);
    m_background->setContentSize(size);
    m_previous->setContentSize({buttonSize, buttonSize});
    m_next->setContentSize({buttonSize, buttonSize});
    m_previous->setPos2D(2, 2);
    m_next->setPos2D(std::max(0.f, size.x - buttonSize - 2), 2);
    m_previous->setEnable(m_page > 0);
    m_next->setEnable(m_page < last);
    showRows(size.x, m_page * PageSize, PageSize, (size.y - bar) / PageSize, bar);
    Drawable2D::setContentSize(size);
}
void GUIListView::nextPage()
{
    if (m_background && (m_page + 1) * PageSize < static_cast<int>(items().size()))
    {
        ++m_page;
        setContentSize(m_background->getContentSize());
    }
}
void GUIListView::prevPage()
{
    if (m_background && m_page > 0)
    {
        --m_page;
        setContentSize(m_background->getContentSize());
    }
}
bool GUIListView::onMousePress(int, vec2 pos)
{
    m_pressedBackground = m_background && m_background->isInTheRect(pos) && !buttonAt(pos) &&
                          !m_previous->getFrameBG()->isInTheRect(pos) && !m_next->getFrameBG()->isInTheRect(pos);
    return m_pressedBackground;
}
bool GUIListView::onMouseRelease(int, vec2)
{
    bool pressed = m_pressedBackground;
    m_pressedBackground = false;
    return pressed;
}
}
