#include "GUITitledFrame.h"
#include "GUIWindowMgr.h"
#include "WorldGuiProjector.h"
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
GUIWindow* GUIWindow::createToolbar(GUIAnchor anchor, vec2 buttonSize, int priority)
{
    auto* w = create("", buttonSize, GUIDock::Center, priority);
    w->m_anchor = anchor;
    w->m_buttonSize = buttonSize;
    w->setIsDragable(false);
    w->setColor(vec4(0, 0, 0, 0));
    w->m_labelFrame->setIsVisible(false);
    for (GUIFrame* border : w->m_borders)
        border->setIsVisible(false);
    w->m_tooltip = GUIFrame::create(vec4(.09f,.11f,.14f,.97f));
    w->m_tooltip->setCornerRadius(8);
    w->m_tooltip->setLocalPriority(50);
    w->m_tooltip->setIsVisible(false);
    w->m_tipText = LabelNew::create(FontMgr::shared()->getSmallFont());
    w->m_tipText->setPos2D(9, 9);
    w->m_tooltip->addChild(w->m_tipText);
    w->addChild(w->m_tooltip);
    return w;
}

void GUIWindow::setToolbarOffset(vec2 offset)
{
    if (offset.x != m_anchor.offset.x || offset.y != m_anchor.offset.y)
    {
        m_anchor.offset = offset;
        m_layoutDirty = true;
    }
}

void GUIWindow::addToolTab(std::string id, std::string caption, std::function<void()> action, bool selected)
{
    auto& tab = addButton(id, caption, action);
    tab.setToolStyle(selected, {});
    ++m_toolTabs;
}

Button& GUIWindow::addTool(std::string id, std::string caption, std::function<void()> action, bool selected,
                           Texture* atlas, vec2 uv0, vec2 uv1, std::string tip)
{
    auto& button = addButton(id, caption, action);
    button.setToolStyle(selected, tip);
    button.setIcon(atlas, uv0, uv1);
    return button;
}

void GUIWindow::layoutTools()
{
    const int count = static_cast<int>(m_order.size());
    const float width = m_viewport.x - 20;
    const auto layout = m_toolTabs ? layoutTabbedToolbar(m_toolTabs, count - m_toolTabs, m_buttonSize, width)
                                   : layoutToolbar(count, m_buttonSize, width);
    setContentSize(layout.size);
    for (size_t i = 0; i < m_order.size(); ++i)
    {
        auto* button = static_cast<Button*>(m_order[i]->widget);
        button->setContentSize(layout.buttons[i].size);
        button->setPos2D(layout.buttons[i].origin);
    }
    GUIWindowMgr::shared()->arrangeWindows();
    m_layoutDirty = false;
}

void GUIWindow::updateTools(float dt)
{
    if (m_openTime < .12f)
    {
        m_openTime = std::min(.12f, m_openTime + dt);
        const float t = 1.f - m_openTime / .12f;
        const vec2 pos = m_anchor.origin(getContentSize(), m_viewport);
        setPos2D(pos.x, pos.y + (m_anchor.position.y > .5f ? 8 : -8) * t * t);
    }
    const vec2 mouse = WorldGuiProjector::screenToGui(Engine::shared()->getMousePos());
    Button* hover = buttonAt(mouse);
    for (Child* child : m_order)
    {
        auto* button = static_cast<Button*>(child->widget);
        button->updateToolStyle(button == hover, GUIWindowMgr::shared()->hasPointerCapture());
    }
    std::string id = hover ? hover->getName() : "";
    if (id != m_hoverId)
    {
        m_hoverTime = 0;
        m_hoverId = id;
    }
    m_hoverTime += dt;
    bool show = hover && !hover->tip().empty() && m_hoverTime > .35f;
    if (show)
    {
        if (m_tipText->getString() != hover->tip())
        {
            m_tipText->setString(hover->tip());
            m_tooltip->setContentSize(m_tipText->getContentSize() + vec2(18, 14));
        }
        const vec2 size = m_tooltip->getContentSize();
        const float x = std::clamp(hover->getWorldPos2D().x + (hover->getFrameSize().x - size.x) * .5f,
                                   0.f, std::max(0.f, m_viewport.x - size.x));
        const vec2 origin = getWorldPos2D();
        const bool below = m_anchor.position.y > .5f;
        float y = below ? origin.y - size.y - 6 : origin.y + getContentSize().y + 5;
        // The secondary toolbar can wrap onto multiple rows.
        for (const auto& bar : GUIWindowMgr::shared()->visibleWindowRects(true))
        {
            if (x < bar.origin.x + bar.size.x && x + size.x > bar.origin.x &&
                y < bar.origin.y + bar.size.y && y + size.y > bar.origin.y)
                y = below ? bar.origin.y - size.y - 6 : bar.origin.y + bar.size.y + 5;
        }
        m_tooltip->setPos2D(x - origin.x, std::clamp(y, 0.f, std::max(0.f, m_viewport.y - size.y)) - origin.y);
    }
    m_tooltip->setIsVisible(show);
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
    const bool wasTabbed = m_toolTabs > 0;
    m_toolTabs = 0;
    stack();
    m_content(*this);
    if (wasTabbed != (m_toolTabs > 0))
    {
        setCornerRadius(m_toolTabs ? 16.f : 0.f);
        setColor(m_toolTabs ? vec4(.065f, .084f, .105f, .9f) : vec4(0, 0, 0, 0));
    }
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
void GUIWindow::logicUpdate(float dt)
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
    if (m_tooltip)
    {
        if (m_layoutDirty)
            layoutTools();
        updateTools(dt);
        return;
    }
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
