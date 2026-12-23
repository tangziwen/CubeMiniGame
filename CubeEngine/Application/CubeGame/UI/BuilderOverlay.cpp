#include "BuilderOverlay.h"
#include "2D/WorldGuiProjector.h"
#include "Engine/Engine.h"
#include "2D/LabelNew.h"
#include "Font/FontMgr.h"
#include <algorithm>

namespace tzw
{
namespace
{
GUIFrame* socketSquare(bool active)
{
    const float size = active ? 14.f : 10.f;
    auto* border = GUIFrame::create(vec4(.05f,.12f,.19f,.94f), vec2(size, size));
    auto* fill = GUIFrame::create(active ? vec4(1,.72f,.12f,1) : vec4(.34f,.9f,1,1), vec2(size-4, size-4));
    fill->setPos2D(2, 2);
    border->addChild(fill);
    border->setLocalPriority(active ? 2 : 1);
    return border;
}
}

void BuilderOverlay::update(bool editingGroup, const std::vector<SceneryEditingController::SocketMarker>& markers)
{
    const auto size = Engine::shared()->winSize();
    if (editingGroup != m_editingGroup || size.x != m_contentSize.x || size.y != m_contentSize.y)
    {
        m_editingGroup = editingGroup;
        setContentSize(size);
    }
    size_t used = 0;
    if (m_activeSocket)
        m_activeSocket->setIsVisible(false);
    for (const auto& marker : markers)
    {
        if (!marker.active && used == m_sockets.size())
            m_sockets.push_back(nullptr);
        auto*& square = marker.active ? m_activeSocket : m_sockets[used++];
        if (!square)
        {
            square = socketSquare(marker.active);
            addChild(square);
        }
        square->setPos2D(WorldGuiProjector::screenToGui(marker.screen) - square->getContentSize() * .5f);
        square->setIsVisible(true);
    }
    for (; used < m_sockets.size(); ++used)
        m_sockets[used]->setIsVisible(false);
}

void BuilderOverlay::updateBanner(BuilderFeedback::Tool tool)
{
    if (!tool.action)
    {
        if (m_banner)
            m_banner->setIsVisible(false);
        return;
    }
    if (!m_banner)
    {
        m_banner = GUIFrame::create(vec4(.055f,.08f,.12f,.93f));
        m_banner->setCornerRadius(12);
        m_banner->setLocalPriority(3);
        m_category = GUIFrame::create(vec2(78, 38));
        m_category->setCornerRadius(9);
        m_category->setPos2D(4, 4);
        m_banner->addChild(m_category);
        auto* font = FontMgr::shared()->getDefaultFont();
        m_categoryText = LabelNew::create(font);
        m_category->addChild(m_categoryText);
        m_action = LabelNew::create(font);
        m_banner->addChild(m_action);
        addChild(m_banner);
    }
    if (m_theme != tool.theme)
    {
        m_theme = tool.theme;
        m_category->setColor(BuilderFeedback::color(m_theme));
        m_categoryText->setString(BuilderFeedback::category(m_theme));
        m_categoryText->setPos2D((m_category->getContentSize() - m_categoryText->getContentSize()) * .5f);
    }
    if (m_action->getString() != tool.action)
    {
        m_action->setString(tool.action);
        const auto text = m_action->getContentSize();
        const float width = std::max(118.f, text.x + 36);
        m_action->setPos2D(82 + (width - text.x) * .5f, (46 - text.y) * .5f);
        m_banner->setContentSize({82 + width, 46});
    }
    const vec2 size = m_banner->getContentSize();
    m_banner->setPos2D((m_contentSize.x - size.x) * .5f, m_contentSize.y * .91f - size.y * .5f);
    m_banner->setIsVisible(true);
}

// Concentric translucent rings leave the scene and the pointer unobstructed.
void BuilderOverlay::setRenderRect()
{
    m_mesh->clear();
    if (!m_editingGroup)
        return;
    const float w = m_contentSize.x, h = m_contentSize.y;
    const float depth = std::min(w, h) * .07f;
    const float stops[] = {0, .05f, .32f, 1};
    const float alpha[] = {.66f, .43f, .17f, 0};
    for (int i = 0; i < 4; ++i)
    {
        const float d = depth * stops[i];
        const vec4 color(.25f, .77f, 1, alpha[i]);
        for (auto p : {vec3(d,d,-1), vec3(w-d,d,-1), vec3(w-d,h-d,-1), vec3(d,h-d,-1)})
            m_mesh->addVertex(VertexData(p, color));
        if (!i)
            continue;
        for (int j = 0; j < 4; ++j)
        {
            const int a = 4*(i-1) + j, b = 4*(i-1) + (j+1)%4;
            for (int index : {a,b,b+4,a,b+4,a+4})
                m_mesh->addIndex(index);
        }
    }
    m_mesh->finish();
}
}
