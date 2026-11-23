#pragma once

#include "EngineSrc/Base/Camera.h"
#include "EngineSrc/Event/Event.h"

#include <bitset>

namespace tzw
{
class TerrainEditSystem;

class AvatarCamera : public Camera, public EventListener
{
public:
    explicit AvatarCamera(Camera& source);
    bool beginVisit(Camera& builder, const TerrainEditSystem& terrain);
    void endVisit();
    bool onKeyPress(int key) override;
    bool onKeyRelease(int key) override;
    bool onMouseMove(vec2 position) override;
    bool onMouseRelease(int button, vec2 position) override;
    void logicUpdate(float dt) override;

private:
    bool setWalkKey(int key, bool down);
    const TerrainEditSystem* m_terrain = nullptr;
    std::bitset<4> m_walkKeys;
    vec2 m_lastPointer;
    bool m_hasPointer = false;
    float m_pitch = 0;
    float m_yaw = 0;
};
}
