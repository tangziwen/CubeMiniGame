#include "GUIDropDown.h"
#include "GUIWindowMgr.h"
#include "RetainedUISystem.h"
#include "Engine/Engine.h"
#include "Font/FontMgr.h"
#include <algorithm>
namespace tzw
{
// The option list belongs to the control, even when its temporary scene layer is destroyed first.
class GUIDropDown::PopupFrame final : public GUIFrame
{
  public:
    explicit PopupFrame(GUIDropDown& owner) : m_owner(owner)
    {
        setColor({.075f, .095f, .12f, 1});
        setIsVisible(false);
        addChild(owner.m_list);
    }
    ~PopupFrame() override
    {
        detachChild(m_owner.m_list);
        m_owner.m_list->setParent(nullptr);
        m_owner.m_popup = nullptr;
        GUIWindowMgr::shared()->closePopup(&m_owner);
    }

  private:
    GUIDropDown& m_owner;
};

GUIDropDown* GUIDropDown::create()
{
    auto* drop = new GUIDropDown();
    drop->initText(" ", FontMgr::shared()->getSmallFont());
    drop->m_arrow =
        GUIShape::create(GUIShape::Kind::Triangle, GUIShape::Fill::Solid, {9, 5}, {.76f, .82f, .86f, 1});
    drop->addChild(drop->m_arrow);
    drop->m_arrow->setLocalPriority(1);
    drop->setCaptionInset(4, 18);
    drop->fitCaptionToFrame();
    drop->setContentSize({160, 22});
    drop->m_list = GUIListView::create();
    drop->m_list->useWindowInput();
    drop->m_list->setOnSelected(
        [drop]
        {
            drop->display();
            drop->collapse();
            auto change = drop->m_changed;
            if (change)
                change();
        });
    drop->setOnBtnClicked(
        [drop](Button*)
        {
            if (drop->isExpanded())
                drop->collapse();
            else
                drop->expand();
        });
    return drop;
}
GUIDropDown::~GUIDropDown()
{
    collapse();
    delete m_popup;
    delete m_list;
}
void GUIDropDown::bind(std::string caption, std::vector<GUIChoice> items, std::optional<std::string> selected,
                       std::string placeholder)
{
    m_caption = std::move(caption);
    m_placeholder = std::move(placeholder);
    m_list->setItems(std::move(items));
    if (selected)
        m_list->setSelected(std::move(*selected));
    display();
    if (isExpanded())
    {
        if (m_list->items().empty())
            collapse();
        else
            positionPopup();
    }
}
void GUIDropDown::display()
{
    int index = m_list->selectedIndex();
    const auto& value = index < 0 ? m_placeholder : m_list->items()[index].caption;
    setCaption(value.empty() ? m_caption : m_caption + "   " + value);
}
void GUIDropDown::setSelected(std::string id)
{
    m_list->setSelected(std::move(id));
    display();
}
bool GUIDropDown::isExpanded() const
{
    return m_popup && m_popup->getIsVisible();
}
void GUIDropDown::setContentSize(const vec2& size)
{
    Button::setContentSize(size);
    if (m_arrow)
        m_arrow->setPos2D(std::max(0.f, size.x - 14), (size.y - 5) * .5f);
}
void GUIDropDown::setEnable(bool enabled)
{
    Button::setEnable(enabled);
    if (!enabled)
        collapse();
}
void GUIDropDown::expand()
{
    if (isExpanded() || !isEnable() || m_list->items().empty() || !getIsVisible())
        return;
    auto* layer = RetainedUISystem::shared()->findOrCreateLayer("window_popups", 175);
    if (!layer)
        return;
    if (!m_popup)
        m_popup = new PopupFrame(*this);
    layer->addChild(m_popup);
    GUIWindowMgr::shared()->openPopup(this);
    m_popup->setIsVisible(true);
    m_first = std::max(0, m_list->selectedIndex());
    positionPopup();
}
void GUIDropDown::collapse()
{
    if (!isExpanded())
        return;
    m_popup->setIsVisible(false);
    GUIWindowMgr::shared()->closePopup(this);
    if (auto* layer = m_popup->getParent())
    {
        layer->detachChild(m_popup);
        m_popup->setParent(nullptr);
    }
}
void GUIDropDown::positionPopup()
{
    auto layout = placeDropDown({getWorldPos2D(), getFrameSize()}, Engine::shared()->winSize(),
                                static_cast<int>(m_list->items().size()));
    if (!layout.rows)
    {
        collapse();
        return;
    }
    m_shown = layout.rows;
    auto size = layout.bounds.size, pos = layout.bounds.origin;
    auto oldSize = m_popup->getContentSize(), oldPos = m_popup->getPos2D();
    if (oldSize.x != size.x || oldSize.y != size.y)
        m_popup->setContentSize(size);
    if (oldPos.x != pos.x || oldPos.y != pos.y)
        m_popup->setPos2D(pos);
    m_first = std::clamp(m_first, 0, std::max(0, int(m_list->items().size()) - m_shown));
    m_list->showRows(size.x, m_first, m_shown, size.y / m_shown);
}
bool GUIDropDown::containsPopup(vec2 p) const
{
    return isExpanded() && m_popup->isInTheRect(p);
}
void GUIDropDown::scrollPopup(int delta)
{
    m_first += delta;
    positionPopup();
}
}
