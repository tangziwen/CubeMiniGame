#include "GameViewport.h"
#include "2D/IMGUISystem.h"
#include "Engine/Engine.h"
#include "Event/EventMgr.h"
#include <algorithm>

namespace tzw
{
void GameViewport::setImageRect(vec2 origin, vec2 size)
{
    m_origin = origin;
    m_size = size;
}

bool GameViewport::contains(vec2 pos) const
{
    const auto local = pos - m_origin;
    return local.x >= 0 && local.y >= 0 && local.x < m_size.x && local.y < m_size.y;
}

vec2 GameViewport::gamePosition(vec2 pos) const
{
    return pos - m_origin;
}

bool GameViewport::acceptsPointer(vec2 pos) const
{
    return m_gameFocus && (contains(pos) || Engine::shared()->isUnlimitedCursorRequested()
        || std::find(m_gameButtons.begin(), m_gameButtons.end(), true) != m_gameButtons.end());
}

void GameViewport::setGameFocus(bool focus)
{
    if (focus == m_gameFocus) return;
    if (!focus)
    {
        const auto pos = gamePosition(Engine::shared()->windowMousePos());
        for (int key : m_gameKeys)
        {
            IMGUISystem::shared()->feedKeyRelease(key);
            EventMgr::shared()->handleKeyRelease(key);
        }
        m_gameKeys.clear();
        for (int i = 0; i < static_cast<int>(m_gameButtons.size()); ++i)
        {
            if (m_gameButtons[i]) EventMgr::shared()->handleMouseRelease(i, vec2(pos.x, Engine::shared()->windowHeight() - pos.y));
        }
        m_gameButtons.fill(false);
    }
    m_gameFocus = focus;
    Engine::shared()->refreshCursorMode();
}

bool GameViewport::routeKey(int key, bool down)
{
    if (key == TZW_KEY_F8)
    {
        if (down) setGameFocus(false);
        return false;
    }
    if (!m_gameFocus || key < 0 || key > TZW_KEY_LAST) return false;
    if (down) m_gameKeys.insert(key);
    else if (!m_gameKeys.erase(key)) return false;
    return true;
}

bool GameViewport::isGameButtonDown(int button) const
{
    return button >= 0 && button < static_cast<int>(m_gameButtons.size()) && m_gameButtons[button];
}

bool GameViewport::routeButton(int button, bool down, vec2 pos)
{
    if (button < 0 || button >= static_cast<int>(m_gameButtons.size())) return false;
    if (down)
    {
        if (!m_gameFocus || !Engine::shared()->isUnlimitedCursorRequested())
            setGameFocus(contains(pos));
        if (!m_gameFocus)
        {
            onHostButton(button, true, pos);
            if (button < static_cast<int>(m_hostPressed.size())) m_hostPressed[button] = true;
        }
        m_gameButtons[button] = m_gameFocus;
        return m_gameFocus;
    }
    const bool owned = m_gameButtons[button];
    m_gameButtons[button] = false;
    if (!owned) onHostButton(button, false, pos);
    return owned;
}

bool GameViewport::routeScroll(vec2 offset, vec2 pos)
{
    if (acceptsPointer(pos)) return true;
    m_hostScroll += offset;
    return false;
}

bool GameViewport::takeHostButtonPress(int button)
{
    bool pressed = m_hostPressed[button];
    m_hostPressed[button] = false;
    return pressed;
}

vec2 GameViewport::takeHostScroll()
{
    vec2 scroll = m_hostScroll;
    m_hostScroll = vec2();
    return scroll;
}
}
