#include "SceneryGizmo.h"
#include "3D/Primitive/LinePrimitive.h"
#include "Base/Camera.h"
#include "Engine/Engine.h"
#include <algorithm>
#include <cmath>

namespace tzw
{
namespace
{
constexpr int Segments = 64;
vec3 ring(int i)
{
    const float a = 6.2831853f * i / Segments;
    return {std::cos(a) * .72f, 0, std::sin(a) * .72f};
}

float distanceToLine(vec2 p, vec2 a, vec2 b)
{
    const vec2 d = b - a;
    const float t = vec2::DotProduct(p - a, d) / std::max(.001f, vec2::DotProduct(d, d));
    return (p - (a + d * std::clamp(t, 0.f, 1.f))).length();
}
}

void SceneryGizmo::updateButton(bool down)
{
    // Frame listeners see the hardware state before queued pointer events are dispatched.
    // Allow release to commit this frame. A missed release (e.g. over a panel) cancels next frame.
    if (m_releasePending)
        cancel();
    m_releasePending = dragging() && !down;
}

bool SceneryGizmo::layout(Camera& camera, SceneryPose anchor, vec2 cursor)
{
    if (dragging())
        return true;
    m_hover = None;
    const float depth = vec3::DotProduct(anchor.position - camera.getPos(), camera.getTransform().forward());
    if (depth < camera.getNear() || depth > camera.getFar())
        return false;
    m_size = 2.f * depth * std::tan(camera.getFov() * .008726646f) * 92.f /
             std::max(1.f, Engine::shared()->winSize().y);
    m_anchor = anchor;
    m_anchor.position.y += .12f * m_size;
    auto screen = [&](vec3 p) { return camera.worldToScreen(m_anchor.transform(p * m_size)).xy(); };
    m_center = screen({});
    float closest = 8.f;
    auto consider = [&](Handle handle, vec2 a, vec2 b)
    {
        float distance = distanceToLine(cursor, a, b);
        if (distance < closest)
        {
            closest = distance;
            m_hover = handle;
        }
    };
    vec2 prev = screen(ring(0));
    for (int i = 1; i <= Segments; ++i)
    {
        const vec2 point = screen(ring(i));
        consider(Turn, prev, point);
        prev = point;
    }
    for (int i = 0; i < 3; ++i)
    {
        vec3 axis(0.f);
        axis[i] = 1;
        const vec2 tip = screen(axis);
        m_screenAxes[i] = (tip - m_center) / m_size;
        if ((tip - m_center).length() > 10)
            consider(static_cast<Handle>(i), screen(axis * .12f), tip);
    }
    return true;
}

void SceneryGizmo::draw(LinePrimitive& lines) const
{
    lines.clear();
    const vec3 colors[] = {{1,.18f,.14f}, {.18f,1,.28f}, {.22f,.64f,1}, {1,.73f,.07f}};
    auto line = [&](vec3 a, vec3 b, int handle)
    {
        vec3 color = colors[handle];
        if (handle == m_active)
            color = vec3(1.f);
        else if (!dragging() && handle == m_hover)
            color = color * .55f + vec3(.45f);
        lines.append(m_anchor.transform(a * m_size), m_anchor.transform(b * m_size), color);
    };
    for (int i = 0; i < 3; ++i)
    {
        vec3 axis(0.f);
        axis[i] = 1;
        line({}, axis, i);
        for (int j = 1; j <= 2; ++j)
        {
            vec3 side(0.f);
            side[(i + j) % 3] = .055f;
            line(axis, axis * .84f + side, i);
            line(axis, axis * .84f - side, i);
        }
    }
    for (int i = 1; i <= Segments; ++i)
        line(ring(i - 1), ring(i), Turn);
    lines.initBuffer();
}

bool SceneryGizmo::begin(const SceneryNode& node, vec2 cursor)
{
    if (m_hover == None || dragging())
        return false;
    m_active = m_hover;
    m_id = node.id;
    m_parent = node.parent;
    m_original = node.local;
    m_start = cursor;
    if (m_active != Turn)
        m_axis = m_screenAxes[m_active];
    return true;
}

SceneryPose SceneryGizmo::offset(SceneryPose local, Handle handle, float amount, float step, bool fine)
{
    if (handle == Turn)
    {
        const float increment = fine ? 1.f : 15.f;
        local.yaw = std::remainder(local.yaw + std::round(amount / increment) * increment, 360.f);
    }
    else if (handle != None)
    {
        const float increment = fine ? .01f : std::max(.01f, step);
        local.position[handle] += std::round(amount / increment) * increment;
    }
    return local;
}

SceneryPose SceneryGizmo::preview(vec2 cursor, float step, bool fine) const
{
    if (m_active == Turn)
    {
        auto angle = [&](vec2 p)
        {
            // Intersect the cursor with the horizontal ring in its projected X/Z basis.
            const vec2 v = p - m_center;
            const vec2 x = m_screenAxes[X], z = m_screenAxes[Z];
            return std::atan2(v.x * x.y - v.y * x.x, v.x * z.y - v.y * z.x);
        };
        return offset(m_original, Turn, (angle(cursor) - angle(m_start)) * 57.29578f, step, fine);
    }
    const float travel = vec2::DotProduct(cursor - m_start, m_axis) / std::max(.000001f, vec2::DotProduct(m_axis, m_axis));
    return offset(m_original, m_active, travel, step, fine);
}

bool SceneryGizmo::commit(ScenerySystem& system, int target, vec2 cursor, float step, bool fine)
{
    const auto* node = system.find(target);
    const bool valid = dragging() && target == m_id && node && node->parent == m_parent;
    bool changed = false;
    if (valid && (cursor - m_start).length() >= 2)
    {
        const auto pose = preview(cursor, step, fine);
        const auto world = system.worldPose(m_parent).compose(pose);
        if ((pose.position.distance(m_original.position) > .0001f || pose.yaw != m_original.yaw) &&
            system.transformConflict(target, world, false) == SceneryConflict::None)
            changed = system.setPose(target, pose);
    }
    cancel();
    return changed;
}
}
