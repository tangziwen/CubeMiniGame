#include "GUITitledFrame.h"
#include "GUIWindowMgr.h"
#include "Engine/Engine.h"
#include "Event/EventMgr.h"
#include "Font/FontMgr.h"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace tzw
{
namespace
{
constexpr float RowHeight = 26, Margin = 5;
const vec4 PanelColor(.075f, .095f, .12f, .97f), ButtonColor(.17f, .21f, .26f, 1),
    SelectedColor(.10f, .39f, .46f, 1);
}

GUIWindow* GUIWindow::create(std::string title, vec2 size, GUIDock dock, int priority)
{
    auto* w = create(std::move(title), PanelColor, {size.x, std::max(0.f, size.y - TitleHeight)});
    w->setTitleFont(FontMgr::shared()->getSmallFont());
    w->setIsShowCloseBtn(false);
    w->setIsVisible(false);
    w->m_preferredSize = size;
    w->m_priority = priority;
    w->setLocalPriority(priority);
    w->m_dock = dock;
    w->m_docked = true;
    w->enableLayout();
    if (auto* layer = GUIWindowMgr::shared()->windowLayer())
        layer->addChild(w);
    return w;
}
void GUIWindow::enableLayout()
{
    if (m_layoutEnabled)
        return;
    m_layoutEnabled = true;
    GUIWindowMgr::shared()->track(this);
    GUIWindowMgr::shared()->windowLayer();
    // The manager dispatches to the foremost window, including a captured drag beyond its bounds.
    EventMgr::shared()->removeNodeEventListener(this);
    EventMgr::shared()->removeNodeEventListener(m_closeBtn);
}
template <class T, class Create> T& GUIWindow::control(std::string id, Create create)
{
    enableLayout();
    auto& child = m_controls[id];
    if (child.widget && typeid(*child.widget) != typeid(T))
        removeControl(child);
    if (!child.widget)
    {
        T* node = create();
        node->onLayoutChanged = [this]
        {
            m_layoutDirty = true;
        };
        node->setName(id);
        addChild(node);
        child.widget = node;
        if (auto* group = dynamic_cast<GUIChoiceGroup*>(node))
            group->useWindowInput();
        if (auto* button = dynamic_cast<Button*>(node))
        {
            EventMgr::shared()->removeNodeEventListener(button);
            button->fitCaptionToFrame();
        }
    }
    if (!child.included)
        m_order.push_back(&child);
    child.included = true;
    child.minimumWidth = m_minimumWidth;
    m_layoutDirty = true;
    return *static_cast<T*>(child.widget);
}
void GUIWindow::removeControl(Child& child)
{
    if (auto* button = dynamic_cast<Button*>(child.widget))
        GUIWindowMgr::shared()->forgetControl(button);
    detachChild(child.widget);
    child.widget->setParent(nullptr);
    delete child.widget;
    child.widget = nullptr;
}
Button& GUIWindow::addButton(std::string id, std::string text, std::function<void()> click, bool selected)
{
    auto& button =
        control<Button>(std::move(id), [] { return Button::create(" ", FontMgr::shared()->getSmallFont()); });
    button.setCaption(selected ? "> " + text : text);
    auto color = selected ? SelectedColor : ButtonColor;
    auto previous = button.getFrameBG()->getColor();
    if (previous.x != color.x || previous.y != color.y || previous.z != color.z || previous.w != color.w)
        button.getFrameBG()->setColor(color);
    button.setOnBtnClicked(
        [this, click = std::move(click)](Button*)
        {
            if (click)
                click();
            changed();
        });
    return button;
}
LabelNew& GUIWindow::addLabel(std::string id, std::string text)
{
    auto& label =
        control<LabelNew>(std::move(id), [] { return LabelNew::create(FontMgr::shared()->getSmallFont()); });
    label.setString(text);
    return label;
}
void GUIWindow::addNote(std::string text)
{
    addLabel("@note/" + std::to_string(m_note++), std::move(text));
}
GUITextInput& GUIWindow::addTextInput(std::string id, std::string caption, std::string value,
                                      std::function<void(const std::string&)> commit)
{
    auto& input = control<GUITextInput>(std::move(id), &GUITextInput::create);
    input.bind(std::move(caption), std::move(value),
               [this, commit = std::move(commit)](const std::string& text)
               {
                   if (commit)
                       commit(text);
                   changed();
               });
    return input;
}

GUINumberInput& GUIWindow::addNumber(std::string id, std::string caption, float value,
                                     std::function<void(float)> commit)
{
    auto& input = control<GUINumberInput>(std::move(id), &GUINumberInput::create);
    input.bind(std::move(caption), value,
               [this, commit = std::move(commit)](float number)
               {
                   if (commit)
                       commit(number);
                   changed();
               });
    return input;
}
GUIIntegerInput& GUIWindow::addInteger(std::string id, std::string caption, int value,
                                       std::function<void(int)> commit)
{
    auto& input = control<GUIIntegerInput>(std::move(id), &GUIIntegerInput::create);
    input.bind(std::move(caption), value,
               [this, commit = std::move(commit)](int number)
               {
                   if (commit)
                       commit(number);
                   changed();
               });
    return input;
}
GUICheckBox& GUIWindow::addCheckBox(std::string id, std::string text, bool checked,
                                    std::function<void(bool)> change)
{
    auto& box = control<GUICheckBox>(std::move(id), [] { return GUICheckBox::create(); });
    box.setCaption(text);
    box.setChecked(checked);
    box.setOnChanged(
        [this, change = std::move(change)](bool value)
        {
            if (change)
                change(value);
            changed();
        });
    return box;
}
void GUIWindow::bindChoices(GUIChoiceGroup& group, std::vector<GUIChoice> items, float width,
                            const std::optional<std::string>& selected)
{
    group.setCellWidth(width);
    group.setItems(std::move(items));
    if (selected)
        group.setSelected(*selected);
    group.setOnSelected(
        [this]
        {
            invalidate();
            changed();
        });
}
GUIRadioGroup& GUIWindow::addRadioGroup(std::string id, std::vector<GUIChoice> options, std::string selected)
{
    auto& group = control<GUIRadioGroup>(std::move(id), &GUIRadioGroup::create);
    bindChoices(group, std::move(options), 0, selected);
    return group;
}
GUITabBar& GUIWindow::addTabs(std::string id, std::vector<GUIChoice> tabs, float width)
{
    auto& bar = control<GUITabBar>(std::move(id), &GUITabBar::create);
    bindChoices(bar, std::move(tabs), width, std::nullopt);
    return bar;
}
GUIListView& GUIWindow::addList(std::string id, std::vector<GUIChoice> items, std::optional<std::string> selected)
{
    auto& list = control<GUIListView>(std::move(id), [] { return GUIListView::create(); });
    bindChoices(list, std::move(items), 0, selected);
    return list;
}
GUIItemGrid& GUIWindow::addGrid(std::string id, std::vector<GUIChoice> items, float width,
                                std::optional<std::string> selected)
{
    auto& grid = control<GUIItemGrid>(std::move(id), &GUIItemGrid::create);
    bindChoices(grid, std::move(items), width, selected);
    return grid;
}
GUIDropDown& GUIWindow::addDropDown(std::string id, std::string caption, std::vector<GUIChoice> options,
                                    std::optional<std::string> selected, std::string placeholder)
{
    auto& drop = control<GUIDropDown>(std::move(id), &GUIDropDown::create);
    drop.bind(std::move(caption), std::move(options), std::move(selected), std::move(placeholder));
    drop.setOnSelected([this] { changed(); });
    return drop;
}
GUISlider& GUIWindow::addSlider(std::string id, std::string caption, float value, float low, float high,
                                std::function<void(float)> adjust, int precision)
{
    auto& slider = control<GUISlider>(std::move(id), &GUISlider::create);
    slider.bind(std::move(caption), value, low, high, precision,
                [this, adjust = std::move(adjust)](float v)
                {
                    if (adjust)
                        adjust(v);
                    changed();
                });
    return slider;
}
void GUIWindow::setContent(std::function<void(GUIWindow&)> content)
{
    enableLayout();
    m_newContent = true;
    m_content = std::move(content);
    invalidate();
}
void GUIWindow::refreshContent()
{
    m_dirty = false;
    if (m_newContent)
    {
        for (auto& entry : m_controls)
            removeControl(entry.second);
        m_controls.clear();
        m_order.clear();
        m_cells.clear();
        m_layoutDirty = true;
        m_newContent = false;
    }
    if (!m_content)
        return;
    m_order.clear();
    for (auto& entry : m_controls)
        entry.second.included = false;
    m_note = 0;
    stack();
    m_content(*this);
    for (auto it = m_controls.begin(); it != m_controls.end();)
    {
        if (it->second.included)
        {
            ++it;
            continue;
        }
        removeControl(it->second);
        it = m_controls.erase(it);
    }
    m_layoutDirty = true;
}
void GUIWindow::setCloseAction(std::function<void()> action)
{
    setIsShowCloseBtn(bool(action));
    m_closeBtn->setOnBtnClicked(
        [action = std::move(action)](Button*)
        {
            if (action)
                action();
        });
}
void GUIWindow::changed()
{
    auto callback = m_changed;
    if (callback)
        callback();
}
void GUIWindow::setPreferredSize(vec2 size)
{
    if (m_preferredSize.x == size.x && m_preferredSize.y == size.y)
        return;
    m_preferredSize = size;
    m_layoutDirty = true;
}
void GUIWindow::setModal(bool modal)
{
    if (m_modal == modal)
        return;
    m_modal = modal;
    // Modal windows draw above the ordinary priority range used by the game viewport.
    setLocalPriority(m_priority + (modal ? 100000 : 0));
    m_layoutDirty = true;
}
void GUIWindow::setDock(GUIDock dock)
{
    if (m_dock == dock)
        return;
    m_dock = dock;
    m_moved = false;
    m_layoutDirty = true;
}
void GUIWindow::resetScroll()
{
    m_first = 0;
    m_layoutDirty = true;
}
void GUIWindow::scroll(int delta)
{
    m_first = std::clamp(m_first + delta, 0, std::max(0, m_layout.rows - m_visibleRows));
    layoutContent();
}
bool GUIWindow::contains(vec2 p)
{
    auto origin = getWorldPos2D(), size = getOuterContentSize();
    return getIsVisible() && p.x >= origin.x && p.x < origin.x + size.x && p.y >= origin.y &&
           p.y < origin.y + size.y;
}
namespace
{
Button* hitButton(Node* parent, vec2 pos)
{
    for (size_t i = parent->getChildrenAmount(); i > 0; --i)
    {
        Node* child = parent->getChildByIndex(i - 1);
        if (!child->getIsVisible())
            continue;
        if (auto* button = dynamic_cast<Button*>(child))
        {
            if (button->getFrameBG()->isInTheRect(pos))
                return button;
        }
        else if (auto* nested = hitButton(child, pos))
            return nested;
    }
    return nullptr;
}
}
Button* GUIWindow::buttonAt(vec2 pos)
{
    return contains(pos) ? hitButton(this, pos) : nullptr;
}
void GUIWindow::update(bool visible)
{
    if (!visible)
    {
        setIsVisible(false);
        return;
    }
    if (m_docked)
    {
        auto* layer = GUIWindowMgr::shared()->windowLayer();
        if (!layer)
            return;
        if (getParent() != layer)
        {
            if (getParent())
                removeFromParent();
            layer->addChild(this);
            m_layoutDirty = true;
        }
    }
    setIsVisible(true);
    logicUpdate(0);
}
void GUIWindow::logicUpdate(float)
{
    if (!m_layoutEnabled || !getIsVisible())
        return;
    auto screen = Engine::shared()->winSize();
    if (m_viewport.x != screen.x || m_viewport.y != screen.y)
    {
        m_viewport = screen;
        m_layoutDirty = true;
    }
    if (m_dirty)
        refreshContent();
    if (m_layoutDirty)
        layoutContent();
}
void GUIWindow::layoutContent()
{
    float width = m_docked ? std::min(m_preferredSize.x, m_viewport.x) : getContentSize().x;
    float inner = std::max(1.f, width - 2 * Margin);
    m_cells.clear();
    std::vector<float> widths;
    for (auto* child : m_order)
    {
        if (!child->widget->isVisibleInLayout())
            continue;
        auto* label = dynamic_cast<LabelNew*>(child->widget);
        auto* group = dynamic_cast<GUIChoiceGroup*>(child->widget);
        int count = group ? group->measureRows(inner) : 1;
        if (label)
        {
            label->setWrapWidth(std::max(1.f, inner - 8), RowHeight);
            count = label->lineCount();
        }
        for (int i = 0; i < count; ++i)
        {
            m_cells.push_back(child);
            widths.push_back(label || group ? 0 : child->minimumWidth);
        }
        child->widget->setClippedByLayout(true);
    }
    m_layout.arrange(inner, 4, widths);
    if (m_docked)
    {
        float height =
            std::min({m_viewport.y, m_preferredSize.y, TitleHeight + RowHeight * m_layout.rows + Margin});
        vec2 size(width, std::max(0.f, height - TitleHeight));
        if (size.x != m_contentSize.x || size.y != m_contentSize.y)
            setContentSize(size);
        if (m_moved)
        {
            auto pos = getPos2D();
            setPos2D(std::clamp(pos.x, 0.f, std::max(0.f, m_viewport.x - width)),
                     std::clamp(pos.y, 0.f, std::max(0.f, m_viewport.y - height)));
        }
        GUIWindowMgr::shared()->arrangeWindows();
    }
    m_visibleRows = std::max(0, int(m_contentSize.y / RowHeight));
    m_first = std::clamp(m_first, 0, std::max(0, m_layout.rows - m_visibleRows));
    std::string title = m_title;
    if (m_visibleRows < m_layout.rows)
        title += "   " + std::to_string(m_first + 1) + "-" + std::to_string(m_first + m_visibleRows) + "/" +
                 std::to_string(m_layout.rows);
    m_label->setString(title);
    for (size_t i = 0; i < m_cells.size();)
    {
        auto* widget = m_cells[i]->widget;
        auto cell = m_layout.cells[i];
        if (auto* group = dynamic_cast<GUIChoiceGroup*>(widget))
        {
            int rows = group->measureRows(inner);
            int first = std::max(cell.row, m_first), end = std::min(cell.row + rows, m_first + m_visibleRows);
            if (end > first)
            {
                group->showRows(inner, first - cell.row, end - first, RowHeight);
                group->setPos2D(Margin, m_contentSize.y - (end - m_first) * RowHeight);
                group->setClippedByLayout(false);
            }
            i += rows;
            continue;
        }
        if (auto* label = dynamic_cast<LabelNew*>(widget))
        {
            int end = cell.row + label->lineCount();
            int firstVisible = std::max(m_first, cell.row);
            int visible = std::min(end, m_first + m_visibleRows) - firstVisible;
            if (visible > 0)
            {
                label->showLines(firstVisible - cell.row, visible);
                label->setPos2D(Margin + 4, m_contentSize.y - (firstVisible - m_first + 1) * RowHeight + 8);
                label->setClippedByLayout(false);
            }
            i += label->lineCount();
            continue;
        }
        if (cell.row >= m_first && cell.row < m_first + m_visibleRows)
        {
            auto* button = static_cast<Button*>(widget);
            vec2 size(cell.width, RowHeight - 4);
            if (size.x != button->getFrameSize().x || size.y != button->getFrameSize().y)
                button->setContentSize(size);
            button->setPos2D(Margin + cell.x, m_contentSize.y - (cell.row - m_first + 1) * RowHeight + 2);
            button->setClippedByLayout(false);
        }
        ++i;
    }
    m_layoutDirty = false;
}
}
