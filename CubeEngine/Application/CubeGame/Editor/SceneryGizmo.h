#pragma once

#include "CubeGame/ScenerySystem.h"
#include "Math/vec2.h"
#include <array>

namespace tzw
{
class Camera;
class LinePrimitive;

class SceneryGizmo
{
  public:
    enum Handle { X, Y, Z, Turn, None };
    bool dragging() const { return m_active != None; }
    void cancel() { m_active = None; m_releasePending = false; }
    void updateButton(bool down);
    bool layout(Camera& camera, SceneryPose anchor, vec2 cursor);
    void draw(LinePrimitive& lines) const;
    bool begin(const SceneryNode& node, vec2 cursor);
    SceneryPose preview(vec2 cursor, float step, bool fine) const;
    bool commit(ScenerySystem& system, int target, vec2 cursor, float step, bool fine);
    static SceneryPose offset(SceneryPose local, Handle handle, float amount, float step, bool fine);

  private:
    Handle m_active = None, m_hover = None;
    vec2 m_center, m_start, m_axis;
    std::array<vec2, 3> m_screenAxes;
    SceneryPose m_anchor, m_original;
    float m_size = 1;
    int m_id = 0, m_parent = 0;
    bool m_releasePending = false;
};
}
