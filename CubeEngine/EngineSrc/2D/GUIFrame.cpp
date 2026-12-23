#include "GUIFrame.h"
#include <algorithm>
#include <cmath>
#include "RetainedUISystem.h"
#include "../Scene/SceneMgr.h"
#include "GUIStyleMgr.h"
#include "../Technique/MaterialPool.h"
namespace tzw {

GUIFrame::GUIFrame()
{
    m_contentSize = vec2(100,100);
    m_mesh = new Mesh();
	m_material = MaterialPool::shared()->getMaterialInstanceFromMaterial("GUIColor");
	m_color = GUIStyleMgr::shared()->defaultPalette()->backGroundColor;
    setCamera(g_GetCurrScene()->defaultGUICamera());
}

GUIFrame::~GUIFrame()
{
    RetainedUISystem::shared()->retireGeometry(m_mesh);
}

void GUIFrame::setCornerRadius(float radius)
{
    if (m_cornerRadius == radius)
        return;
    m_cornerRadius = radius;
    setRenderRect();
}

void GUIFrame::setRenderRect()
{
    m_mesh->clear();
    const float r = std::min({m_cornerRadius, m_contentSize.x * .5f, m_contentSize.y * .5f});
    if (r > 0)
    {
        const float w = m_contentSize.x, h = m_contentSize.y;
        const vec2 corners[] = {{w-r, h-r}, {r, h-r}, {r, r}, {w-r, r}};
        constexpr int steps = 6, count = 4 * (steps + 1);
        m_mesh->addVertex(VertexData(vec3(w * .5f, h * .5f, -1), m_color));
        for (int i = 0; i < count; ++i)
        {
            const int corner = i / (steps + 1);
            const float angle = (corner + float(i % (steps + 1)) / steps) * 1.57079633f;
            const vec2 p = corners[corner] + vec2(std::cos(angle), std::sin(angle)) * r;
            m_mesh->addVertex(VertexData(vec3(p.x, p.y, -1), m_color));
            m_mesh->addIndex(0);
            m_mesh->addIndex(i + 1);
            m_mesh->addIndex((i + 1) % count + 1);
        }
        m_mesh->finish();
        return;
    }
	unsigned short indices[] = {
         0,1,2,  0,2,3,
    };
    auto w = m_contentSize.x;
    auto h = m_contentSize.y;
    VertexData vertices[] = {
        // front
		VertexData(vec3(0, 0,  -1.0f), m_color),  // v0
        VertexData(vec3( w,  0,  -1.0f), m_color), // v1
        VertexData(vec3( w,  h,  -1.0f), m_color),  // v2
        VertexData(vec3( 0, h,  -1.0f), m_color)// v3
    };
    m_mesh->addVertices(vertices,sizeof(vertices)/sizeof(VertexData));
    m_mesh->addIndices(indices,sizeof(indices)/sizeof(unsigned short));
    m_mesh->finish();
}

GUIFrame *GUIFrame::create(vec4 color, vec2 size)
{
    auto frame = new GUIFrame();
    frame->setColor(color);
    frame->setContentSize(size);
    return frame;
}

GUIFrame *GUIFrame::create(vec4 color)
{
    auto frame = new GUIFrame();
    frame->setColor(color);
    return frame;
}

GUIFrame *GUIFrame::create(vec2 size)
{
    auto frame = new GUIFrame();
    frame->setColor(vec4(80.0/255,80.0/255,80.0/255,1.0));
    frame->setContentSize(size);
    return frame;
}

void GUIFrame::syncRenderProxy(DrawableFrame& frame)
{
    if (m_mesh->isEmpty()) return;
    syncGUIProxy(frame, m_mesh);
}

void GUIFrame::setContentSize(const vec2 &contentSize)
{
    Drawable2D::setContentSize(contentSize);
    //m_contentSize = contentSize;
    setRenderRect();
}

bool GUIFrame::isInTheRect(vec2 touchPos)
{
    auto origin = getWorldPos2D();
    auto contentSize = m_contentSize;
    touchPos = touchPos - origin;
    if (touchPos.x >=0 && touchPos.x<= contentSize.x  && touchPos.y >=0 && touchPos.y<= contentSize.y)
    {
        return true;
    }else
    {
        return false;
    }
}

void GUIFrame::setColor(vec4 color)
{
	m_color = color;
	setRenderRect();
}

void GUIFrame::setColor(vec3 color)
{
	this->setColor(vec4(color,1.0));
}

} // namespace tzw
