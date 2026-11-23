#include "AvatarCamera.h"

#include "CubeGame/GameState.h"

#include "3D/Terrain/TerrainEditSystem.h"
#include "Event/EventMgr.h"

#include <algorithm>
#include <cmath>

namespace tzw
{
namespace
{
constexpr float EyeHeight = 1.65f;
constexpr float WalkSpeed = 2.4f;
constexpr float LookSensitivity = 0.12f;
constexpr float DegreesPerRadian = 57.2957795f;
enum WalkKey { Forward, Back, Left, Right };
}

AvatarCamera::AvatarCamera(Camera& source)
{
    m_width = source.getWidth();
    m_height = source.getHeight();
    setPerspective(source.getFov(), source.getAspect(), source.getNear(), source.getFar());
    setOffsetPixel(0, 0);
    setStandaloneEventPriority(101);
    EventMgr::shared()->addStandaloneEventListener(this);
}

bool AvatarCamera::beginVisit(Camera& builder, const TerrainEditSystem& terrain)
{
    vec3 forward = builder.getTransform().forward();
    vec3 ground;
    if (!terrain.raycast(builder.getPos(), forward, builder.getFar(), ground))
        return false;
    float height;
    if (!terrain.surfaceHeightNear(ground, 0.5f, height) || std::abs(ground.y - height) > 0.5f)
        return false;

    m_terrain = &terrain;
    m_walkKeys.reset();
    m_hasPointer = false;
    m_pitch = 0;
    m_yaw = std::atan2(-forward.x, -forward.z) * DegreesPerRadian;
    setPos(vec3(ground.x, height + EyeHeight, ground.z));
    setRotateE(vec3(0, m_yaw, 0));
    reCache();
    return true;
}

void AvatarCamera::endVisit()
{
    m_terrain = nullptr;
    m_walkKeys.reset();
    m_hasPointer = false;
}

bool AvatarCamera::setWalkKey(int key, bool down)
{
    if (!m_terrain)
        return false;
    switch (key)
    {
    case TZW_KEY_W: m_walkKeys.set(Forward, down); break;
    case TZW_KEY_S: m_walkKeys.set(Back, down); break;
    case TZW_KEY_A: m_walkKeys.set(Left, down); break;
    case TZW_KEY_D: m_walkKeys.set(Right, down); break;
    default: return false;
    }
    return true;
}

bool AvatarCamera::onKeyPress(int key)
{
    return setWalkKey(key, true);
}

bool AvatarCamera::onKeyRelease(int key)
{
    if (m_terrain && key == TZW_KEY_ESCAPE)
    {
        GameState::shared()->returnToBuilder();
        return true;
    }
    return setWalkKey(key, false);
}

bool AvatarCamera::onMouseMove(vec2 position)
{
    if (!m_terrain)
        return false;
    if (m_hasPointer)
    {
        const vec2 delta = position - m_lastPointer;
        m_yaw = std::remainder(m_yaw - delta.x * LookSensitivity, 360.0f);
        m_pitch = std::clamp(m_pitch + delta.y * LookSensitivity, -85.0f, 85.0f);
        setRotateE(vec3(m_pitch, m_yaw, 0));
    }
    m_lastPointer = position;
    m_hasPointer = true;
    return true;
}

bool AvatarCamera::onMouseRelease(int button, vec2)
{
    if (!m_terrain || button != TZW_MOUSE_BUTTON_RIGHT)
        return false;
    GameState::shared()->returnToBuilder();
    return true;
}

void AvatarCamera::logicUpdate(float dt)
{
    if (!m_terrain || m_walkKeys.none() || dt <= 0)
        return;
    const float yaw = m_yaw / DegreesPerRadian;
    const vec3 forward(-std::sin(yaw), 0, -std::cos(yaw));
    const vec3 right(std::cos(yaw), 0, -std::sin(yaw));
    vec3 direction = forward * (int(m_walkKeys[Forward]) - int(m_walkKeys[Back]))
        + right * (int(m_walkKeys[Right]) - int(m_walkKeys[Left]));
    if (direction.squaredLength() == 0)
        return;
    direction.normalize();
    const float step = WalkSpeed * std::min(dt, 0.1f);
    vec3 foot = getPos() - vec3(0, EyeHeight, 0) + direction * step;
    float height;
    if (m_terrain->surfaceHeightNear(foot, step + 0.15f, height) && std::abs(height - foot.y) <= step + 0.15f)
        setPos(vec3(foot.x, height + EyeHeight, foot.z));
}
}
