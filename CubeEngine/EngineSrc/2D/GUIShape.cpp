#include "GUIShape.h"
#include <algorithm>
#include <cmath>

namespace tzw
{
GUIShape* GUIShape::create(Kind kind, Fill fill, vec2 size, vec4 color, float stroke)
{
    auto* shape = new GUIShape();
    shape->m_kind = kind;
    shape->m_fill = fill;
    shape->m_stroke = std::max(0.f, stroke);
    shape->m_color = color;
    shape->setContentSize(size);
    return shape;
}
void GUIShape::setFill(Fill fill)
{
    if (m_fill == fill)
        return;
    m_fill = fill;
    setRenderRect();
}
void GUIShape::setStroke(float stroke)
{
    stroke = std::max(0.f, stroke);
    if (m_stroke == stroke)
        return;
    m_stroke = stroke;
    setRenderRect();
}
void GUIShape::setRenderRect()
{
    m_mesh->clear();
    const vec2 center = m_contentSize * .5f;
    const float radius = std::min(center.x, center.y);
    if (radius <= 0 || (m_fill == Fill::Outline && m_stroke == 0))
        return;
    const bool ring = m_fill == Fill::Outline && m_stroke < radius;
    const int count = m_kind == Kind::Circle ? 32 : (m_kind == Kind::Triangle ? 3 : 4);
    auto vertex = [&](vec2 point)
    {
        m_mesh->addVertex(VertexData({point.x, point.y, -1}, m_color));
    };
    vec2 corners[] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    const vec2 triangle[] = {{-1, 1}, {0, -1}, {1, 1}};
    if (!ring)
        vertex(center);
    for (int i = 0; i < count; ++i)
    {
        float a = 6.283185307f * i / count;
        vec2 dir = m_kind == Kind::Circle ? vec2(std::cos(a), std::sin(a))
                                          : (m_kind == Kind::Triangle ? triangle[i] : corners[i]);
        vec2 extent = m_kind == Kind::Circle ? vec2(radius, radius) : center;
        vertex(center + vec2(dir.x * extent.x, dir.y * extent.y));
        if (ring)
            vertex(center + vec2(dir.x * (extent.x - m_stroke), dir.y * (extent.y - m_stroke)));
    }
    for (int i = 0; i < count; ++i)
    {
        auto next = (i + 1) % count;
        if (ring)
        {
            m_mesh->addIndex(2 * i);
            m_mesh->addIndex(2 * next);
            m_mesh->addIndex(2 * next + 1);
            m_mesh->addIndex(2 * i);
            m_mesh->addIndex(2 * next + 1);
            m_mesh->addIndex(2 * i + 1);
        }
        else
        {
            m_mesh->addIndex(0);
            m_mesh->addIndex(i + 1);
            m_mesh->addIndex(next + 1);
        }
    }
    m_mesh->finish();
}
}
