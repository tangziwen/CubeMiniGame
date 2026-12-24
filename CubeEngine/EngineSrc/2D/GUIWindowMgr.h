#pragma once

#include "GUILayout.h"
#include "../Engine/EngineDef.h"
#include "../Event/Event.h"
#include <vector>

namespace tzw
{
class GUIWindow;
class GUITextInput;
class GUIDropDown;
class Node;
class Button;
class GUIWindowMgr : public Singleton<GUIWindowMgr>, public EventListener
{
  public:
    void add(GUIWindow* window);
    void track(GUIWindow* window);
    void remove(GUIWindow* window);
    void focus(GUIWindow* window);
    void releaseInput(GUIWindow* window);
    void forgetControl(Button* button);
    void focusText(GUITextInput* text, bool commit = true);
    GUITextInput* focusedText() const
    {
        return m_keyboard;
    }
    bool controlDown() const
    {
        return m_controlDown;
    }
    bool hasPointerCapture() const
    {
        return m_pressedButton >= 0;
    }
    bool coversScreenPoint(vec2 screen);
    Node* windowLayer();
    void openPopup(GUIDropDown* owner);
    void closePopup(GUIDropDown* owner);
    void updatePopup();
    void arrangeWindows();
    std::vector<GUILayoutRect> visibleWindowRects(bool toolbarsOnly = false) const;
    bool onMousePress(int button, vec2 pos) override;
    bool onMouseMove(vec2 pos) override;
    bool onMouseRelease(int button, vec2 pos) override;
    bool onScroll(vec2 offset) override;
    bool onKeyPress(int key) override;
    bool onKeyRelease(int key) override;
    bool onCharInput(unsigned int c) override;

  private:
    GUIWindow* hit(vec2 pos);
    std::vector<GUIWindow*> m_windows;
    GUITextInput* m_keyboard = nullptr;
    GUIWindow* m_pressed = nullptr;
    Button* m_pressedControl = nullptr;
    int m_pressedButton = -1, m_swallowRelease = -1;
    bool m_controlDown = false;
    bool m_popupPress = false;
    GUIDropDown* m_popup = nullptr;
    Node* m_layer = nullptr;
};
}
