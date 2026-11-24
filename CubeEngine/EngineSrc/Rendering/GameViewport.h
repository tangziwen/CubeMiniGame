#ifndef TZW_GAME_VIEWPORT_H
#define TZW_GAME_VIEWPORT_H

#include "Math/vec2.h"
#include <array>
#include <set>

struct ImDrawData;

namespace tzw
{
class DeviceTexture;
class Scene;

// The host draws its UI after the complete game frame has been composed.
class GameViewport
{
public:
    virtual ~GameViewport() = default;
    virtual void updateLayout(vec2 framebufferSize) = 0;
    vec2 imageSize() const { return m_size; }
    vec2 imageOrigin() const { return m_origin; }
    virtual ImDrawData* drawHost(Scene* scene, DeviceTexture* gameFrame) = 0;

    bool routeKey(int key, bool down);
    bool routeButton(int button, bool down, vec2 windowPos);
    bool routeScroll(vec2 offset, vec2 windowPos);
    bool acceptsPointer(vec2 windowPos) const;
    bool hasGameFocus() const { return m_gameFocus; }
    bool isGameButtonDown(int button) const;
    vec2 gamePosition(vec2 windowPos) const;

protected:
    virtual void onHostButton(int button, bool down, vec2 pos) {}
    void setImageRect(vec2 origin, vec2 size);
    bool takeHostButtonPress(int button);
    vec2 takeHostScroll();

private:
    bool contains(vec2 windowPos) const;
    void setGameFocus(bool focus);

    vec2 m_origin;
    vec2 m_size;
    bool m_gameFocus = false;
    std::set<int> m_gameKeys;
    std::array<bool, 8> m_gameButtons{};
    std::array<bool, 3> m_hostPressed{};
    vec2 m_hostScroll;
};
}
#endif
