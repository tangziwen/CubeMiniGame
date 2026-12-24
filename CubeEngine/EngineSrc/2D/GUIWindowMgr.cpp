#include "GUIWindowMgr.h"
#include "GUIDropDown.h"
#include "GUITitledFrame.h"
#include "RetainedUISystem.h"
#include "WorldGuiProjector.h"
#include "Engine/Engine.h"
#include "Event/EventMgr.h"
#include "Scene/SceneMgr.h"
#include <algorithm>

namespace tzw
{
Node* GUIWindowMgr::windowLayer()
{
    auto* layer = RetainedUISystem::shared()->findOrCreateLayer("windows", 150);
    if (layer != m_layer)
    {
        if (m_layer)
            EventMgr::shared()->removeNodeEventListener(m_layer);
        m_layer = layer;
        if (layer)
        {
            setIsSwallow(true);
            layer->setNodeEventPriority(1000000);
            EventMgr::shared()->addNodeEventPriorityListener(layer, this);
        }
    }
    return layer;
}
void GUIWindowMgr::add(GUIWindow* window)
{
    track(window);
    if (!window->getParent())
        g_GetCurrScene()->addNode(window);
    focus(window);
}
void GUIWindowMgr::track(GUIWindow* window)
{
    if (std::find(m_windows.begin(), m_windows.end(), window) == m_windows.end())
        m_windows.push_back(window);
}
void GUIWindowMgr::focus(GUIWindow* window)
{
    track(window);
    int previous = window->getLocalPriority();
    int front = previous;
    for (auto* other : m_windows)
    {
        if (other == window || other->getParent() != window->getParent() || other->m_modal != window->m_modal)
            continue;
        other->setIsFocus(false);
        int order = other->getLocalPriority();
        if (!other->getIsVisible() || order < previous)
            continue;
        front = std::max(front, order);
        other->setLocalPriority(order - 1);
    }
    window->setIsFocus(true);
    if (front != previous)
        window->setLocalPriority(front);
}
void GUIWindowMgr::releaseInput(GUIWindow* window)
{
    for (Node* node = m_popup; node; node = node->getParent())
        if (node == window)
        {
            m_popup->collapse();
            break;
        }
    for (Node* node = m_keyboard; node; node = node->getParent())
    {
        if (node == window)
        {
            focusText(nullptr, false);
            break;
        }
    }
    if (m_pressed == window)
    {
        window->m_isDraging = false;
        m_pressed = nullptr;
        m_pressedControl = nullptr;
    }
}
void GUIWindowMgr::forgetControl(Button* button)
{
    if (m_pressedControl == button)
        m_pressedControl = nullptr;
    if (m_keyboard == button)
        focusText(nullptr, false);
}
void GUIWindowMgr::remove(GUIWindow* window)
{
    releaseInput(window);
    m_windows.erase(std::remove(m_windows.begin(), m_windows.end(), window), m_windows.end());
}
void GUIWindowMgr::focusText(GUITextInput* input, bool commit)
{
    if (input == m_keyboard)
        return;
    auto* old = m_keyboard;
    m_keyboard = nullptr;
    if (old)
        old->finishEdit(commit);
    m_keyboard = input;
    if (input)
        input->beginEdit();
}
static bool visibleInScene(Node* window)
{
    Node* root = g_GetCurrScene()->root();
    for (Node* node = window; node; node = node->getParent())
    {
        if (!node->getIsVisible())
            return false;
        if (node == root)
            return true;
    }
    return false;
}
void GUIWindowMgr::openPopup(GUIDropDown* owner)
{
    windowLayer();
    if (m_popup && m_popup != owner)
        m_popup->collapse();
    focusText(nullptr);
    m_popup = owner;
}
void GUIWindowMgr::closePopup(GUIDropDown* owner)
{
    if (m_popup != owner)
        return;
    m_popup = nullptr;
    if (m_popupPress)
        m_pressedControl = nullptr;
}
void GUIWindowMgr::updatePopup()
{
    if (!m_popup)
        return;
    if (!visibleInScene(m_popup))
    {
        m_popup->collapse();
        return;
    }
    auto* top = hit(m_popup->getWorldPos2D() + m_popup->getFrameSize() * .5f);
    if (top && top->m_modal)
    {
        Node* parent = m_popup;
        while (parent && parent != top)
            parent = parent->getParent();
        if (!parent)
        {
            m_popup->collapse();
            return;
        }
    }
    m_popup->positionPopup();
}
// Scene traversal draws a later sibling and its entire subtree over earlier siblings.
static bool drawnAbove(Node* candidate, Node* other)
{
    if (candidate->getParent() == other->getParent() && candidate->getLocalPriority() != other->getLocalPriority())
        return candidate->getLocalPriority() > other->getLocalPriority();
    std::vector<Node*> a, b;
    for (Node* node = candidate; node; node = node->getParent())
        a.push_back(node);
    for (Node* node = other; node; node = node->getParent())
        b.push_back(node);
    while (!a.empty() && !b.empty() && a.back() == b.back())
    {
        a.pop_back();
        b.pop_back();
    }
    if (a.empty() || b.empty())
        return !a.empty();
    auto* parent = a.back()->getParent();
    for (size_t i = parent->getChildrenAmount(); i > 0; --i)
    {
        auto* child = parent->getChildByIndex(i - 1);
        if (child == a.back())
            return true;
        if (child == b.back())
            return false;
    }
    return false;
}
GUIWindow* GUIWindowMgr::hit(vec2 pos)
{
    GUIWindow* top = nullptr;
    for (auto* w : m_windows)
    {
        if (!visibleInScene(w) || (!w->m_modal && !w->contains(pos)))
            continue;
        if (!top || (w->m_modal != top->m_modal ? w->m_modal : drawnAbove(w, top)))
            top = w;
    }
    return top;
}
bool GUIWindowMgr::coversScreenPoint(vec2 pos)
{
    auto p = WorldGuiProjector::screenToGui(pos);
    return (m_popup && m_popup->containsPopup(p)) || hit(p) != nullptr;
}
std::vector<GUILayoutRect> GUIWindowMgr::visibleWindowRects(bool toolbarsOnly) const
{
    std::vector<GUILayoutRect> result;
    for (GUIWindow* window : m_windows)
    {
        if (!visibleInScene(window) || (toolbarsOnly && !window->m_tooltip))
            continue;
        result.push_back({window->getWorldPos2D(), window->getOuterContentSize()});
        auto* tip = window->m_tooltip;
        if (!toolbarsOnly && tip && tip->getIsVisible())
            result.push_back({tip->getWorldPos2D(), tip->getContentSize()});
    }
    return result;
}
void GUIWindowMgr::arrangeWindows()
{
    if (!m_layer)
        return;
    std::vector<GUIWindow*> docked;
    std::vector<GUILayoutRect> occupied;
    const std::vector<GUILayoutRect> empty;
    for (auto* w : m_windows)
    {
        if (!w->m_docked || !w->getIsVisible() || w->getParent() != m_layer)
            continue;
        if (w->m_tooltip)
        {
            const vec2 size = w->getOuterContentSize();
            const vec2 pos = w->m_anchor.origin(size, Engine::shared()->winSize());
            w->setPos2D(pos);
            occupied.push_back({pos, size});
        }
        else if (w->m_moved)
            occupied.push_back({w->getPos2D(), w->getOuterContentSize()});
        else
            docked.push_back(w);
    }
    std::stable_sort(docked.begin(), docked.end(), [](auto* a, auto* b) { return a->m_priority < b->m_priority; });
    for (auto* w : docked)
    {
        auto size = w->getOuterContentSize();
        auto pos = dockWindow(w->m_dock, size, Engine::shared()->winSize(), 10, w->m_modal ? empty : occupied);
        w->setPos2D(pos);
        occupied.push_back({pos, size});
    }
}
bool GUIWindowMgr::onMousePress(int button, vec2 pos)
{
    if (m_popup)
    {
        if (m_pressedButton >= 0)
            return true;
        m_pressedButton = button;
        m_popupPress = true;
        m_pressedControl = m_popup->containsPopup(pos) ? m_popup->m_list->buttonAt(pos) : nullptr;
        if (!m_popup->containsPopup(pos))
            m_popup->collapse();
        return true;
    }
    auto* w = hit(pos);
    Button* control = w ? w->buttonAt(pos) : nullptr;
    if (m_keyboard && m_keyboard != control)
        focusText(nullptr);
    if (!w || !w->m_layoutEnabled)
        return false;
    if (m_pressedButton >= 0)
        return true;
    m_pressedButton = button;
    m_pressed = w;
    m_pressedControl = control;
    if (!w->contains(pos))
        return true;
    if (control)
        focus(w);
    else
        w->onMousePress(button, pos);
    if (button == TZW_MOUSE_BUTTON_LEFT)
        if (auto* slider = dynamic_cast<GUISlider*>(control))
            slider->adjustAt(pos.x);
    return true;
}
bool GUIWindowMgr::onMouseMove(vec2 pos)
{
    if (m_popupPress || m_popup)
        return true;
    if (!m_pressed)
        return false;
    if (auto* slider = dynamic_cast<GUISlider*>(m_pressedControl);
        slider && m_pressedButton == TZW_MOUSE_BUTTON_LEFT)
        slider->adjustAt(pos.x);
    else
        m_pressed->onMouseMove(pos);
    return true;
}
bool GUIWindowMgr::onMouseRelease(int button, vec2 pos)
{
    if (button != m_pressedButton)
        return false;
    if (m_popupPress)
    {
        auto* control = m_pressedControl;
        m_pressedControl = nullptr;
        m_pressedButton = -1;
        m_popupPress = false;
        if (m_popup && control && button == TZW_MOUSE_BUTTON_LEFT && m_popup->containsPopup(pos) &&
            m_popup->m_list->buttonAt(pos) == control)
            control->manualTrigger();
        return true;
    }
    auto* w = m_pressed;
    m_pressedButton = -1;
    if (w && w->getIsVisible())
        w->update(true);
    auto* control = m_pressedControl;
    m_pressed = nullptr;
    m_pressedControl = nullptr;
    if (w)
        w->onMouseRelease(button, pos);
    if (w && control && button == TZW_MOUSE_BUTTON_LEFT && hit(pos) == w && w->buttonAt(pos) == control)
        control->manualTrigger();
    return true;
}
bool GUIWindowMgr::onScroll(vec2 offset)
{
    if (m_popup)
    {
        if (offset.y)
            m_popup->scrollPopup(offset.y > 0 ? -1 : 1);
        return true;
    }
    auto* w = hit(WorldGuiProjector::screenToGui(Engine::shared()->getMousePos()));
    if (!w || !w->m_layoutEnabled)
        return false;
    if (offset.y != 0 && !w->m_tooltip)
        w->scroll(offset.y > 0 ? -2 : 2);
    return true;
}
bool GUIWindowMgr::onKeyPress(int key)
{
    if (key == TZW_KEY_LEFT_CONTROL || key == TZW_KEY_RIGHT_CONTROL)
        m_controlDown = true;
    if (m_popup)
    {
        if (key == TZW_KEY_ESCAPE)
            m_popup->collapse();
        m_swallowRelease = key;
        return true;
    }
    if (!m_keyboard)
        return false;
    if (!m_keyboard->isEnable() || !visibleInScene(m_keyboard))
    {
        focusText(nullptr, false);
        return false;
    }
    if (key == TZW_KEY_TAB || key == TZW_KEY_ESCAPE || key == TZW_KEY_ENTER || key == TZW_KEY_KP_ENTER)
        m_swallowRelease = key;
    return m_keyboard->handleKey(key, m_controlDown);
}
bool GUIWindowMgr::onKeyRelease(int key)
{
    if (key == TZW_KEY_LEFT_CONTROL || key == TZW_KEY_RIGHT_CONTROL)
        m_controlDown = false;
    if (key == m_swallowRelease)
    {
        m_swallowRelease = -1;
        return true;
    }
    return m_popup || m_keyboard;
}
bool GUIWindowMgr::onCharInput(unsigned int c)
{
    if (m_keyboard && !visibleInScene(m_keyboard))
        focusText(nullptr, false);
    return m_popup || (m_keyboard && m_keyboard->onCharInput(c));
}
}
