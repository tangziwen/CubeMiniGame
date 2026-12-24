#include "RailPointNameBillboard.h"

#include "2D/LabelNew.h"
#include "Font/FontMgr.h"
#include "2D/WorldBillboardSprite.h"
#include "EngineSrc/Base/Node.h"

#include "2D/GUIWindowMgr.h"
#include "2D/WorldGuiProjector.h"
#include "Engine/Engine.h"
#include "Scene/SceneMgr.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <cmath>

namespace tzw {

namespace
{
constexpr float MarkerSize = 36.f;
constexpr float ActionSize = 28.f;

void setIcon(WorldBillboardSprite& sprite, RailMarkerIcon icon)
{
    const float edge = icon == RailMarkerIcon::Add || icon == RailMarkerIcon::Remove ? ActionSize : MarkerSize;
    const float u = static_cast<int>(icon) * .2f;
    // Keep the hit area in sync with the atlas cell, not the entire texture.
    sprite.Drawable2D::setContentSize({edge, edge});
    sprite.setRenderRect({edge, edge}, {u, 0}, {u + .2f, 1});
}
}

RailLabelLayout::Key RailLabelLayout::key(const RailLineControlPoint& point)
{
    return {point.kind, point.kind == RailLineControlPointKind::Station ? point.stationId : point.routePointId};
}

const RailLabelPosition* RailLabelLayout::find(Key key) const
{
    auto it = m_visible.find(key);
    return it == m_visible.end() ? nullptr : &it->second;
}

bool RailLabelLayout::place(vec2 anchor, vec2 size, vec2 viewport, std::vector<GUILayoutRect>& occupied, vec2& offset)
{
    constexpr float gap = 5.f;
    if (anchor.x < 0 || anchor.y < 0 || anchor.x > viewport.x || anchor.y > viewport.y ||
        size.x + 2 * gap > viewport.x || size.y + 2 * gap > viewport.y)
        return false;

    const vec2 base = size * .5f;
    // Nudge near misses sideways before moving the stack to another row.
    // One row down would put the marker directly over the train.
    const vec2 shifts[] = {{0, 0}, {8, 0}, {-8, 0}, {0, 42}, {0, -84}, {0, 84},
                           {0, -126}, {0, 126}, {0, -168}, {0, 168}};
    for (const vec2& shift : shifts)
    {
        vec2 pos(std::clamp(anchor.x - base.x + shift.x, gap, viewport.x - gap - size.x),
                 std::clamp(anchor.y - base.y + shift.y, gap, viewport.y - gap - size.y));
        bool blocked = false;
        for (const auto& rect : occupied)
        {
            if (pos.x < rect.origin.x + rect.size.x + gap && pos.x + size.x + gap > rect.origin.x &&
                pos.y < rect.origin.y + rect.size.y + gap && pos.y + size.y + gap > rect.origin.y)
            {
                blocked = true;
                break;
            }
        }
        if (!blocked)
        {
            occupied.push_back({pos, size});
            offset = pos + base - anchor;
            return true;
        }
    }
    return false;
}

void RailLabelLayout::arrange(const std::map<Key, RailPointNameBillboard*>& names, const RailLine* line, bool overview)
{
    m_visible.clear();
    if (names.empty())
        return;
    std::map<Key, int> visits;
    if (line)
        for (const auto& point : line->controlPoints)
            ++visits[key(point)];

    auto* scene = g_GetCurrScene();
    auto* camera = scene ? scene->defaultCamera() : nullptr;
    const vec2 viewport = Engine::shared()->winSize();
    if (!camera || viewport.x <= 0 || viewport.y <= 0)
        return;
    auto occupied = GUIWindowMgr::shared()->visibleWindowRects();
    const vec2 cursor = WorldGuiProjector::screenToGui(Engine::shared()->getMousePos());
    RailPointNameBillboard* hovered = nullptr;
    vec2 tipAnchor;
    for (bool priority : {true, false})
    {
        for (const auto& [id, name] : names)
        {
            const auto it = visits.find(id);
            if ((it != visits.end()) != priority || !name->m_marker || !name->m_marker->isOwnerVisible())
                continue;

            const int rows = priority ? it->second : 0;
            const vec2 size(rows ? 114.f : (overview ? 68.f : MarkerSize), MarkerSize + 30.f * std::max(0, rows - 1));
            const vec2 center = (size - vec2(MarkerSize, MarkerSize)) * .5f;
            const vec3 anchor = name->m_anchor;
            vec2 projected, offset;
            const float depth = (camera->getViewProjectionMatrix() * vec4(anchor, 1.f)).w;
            if (depth < camera->getNear() || depth > camera->getFar() ||
                !WorldGuiProjector::project(anchor, projected) || projected.x < 0 || projected.y < 0 ||
                projected.x > viewport.x || projected.y > viewport.y)
            {
                name->hide();
                continue;
            }

            // Keep the tip above passing trains even when the camera is far away.
            const vec2 stack = projected + center;
            const vec2 preferred(std::min(stack.x, viewport.x), std::min(stack.y + 26.f, viewport.y));
            if (!place(preferred, size, viewport, occupied, offset))
            {
                name->hide();
                continue;
            }
            offset += preferred - stack;
            name->m_marker->setScreenOffset(offset);
            m_visible[id] = {anchor, offset, rows};
            const vec2 delta = cursor - (projected + offset);
            if (std::abs(delta.x) <= MarkerSize * .5f && std::abs(delta.y) <= MarkerSize * .5f)
            {
                hovered = name;
                tipAnchor = projected;
            }
        }
    }

    // Expanding a caption must never move a button away from the pointer.
    if (hovered)
    {
        const vec2 size = hovered->m_tip->getContentSize();
        const float y = cursor.y < size.y + 32.f ? cursor.y + size.y * .5f + 24.f : cursor.y - size.y * .5f - 24.f;
        const vec2 desired(cursor.x, y);
        vec2 offset;
        if (place(desired, size, viewport, occupied, offset))
        {
            hovered->m_tip->setScreenOffset(desired + offset - tipAnchor);
            hovered->m_tip->setOwnerVisible(true);
        }
    }
}

WorldBillboardSprite* RailPointNameBillboard::createMarker(Node* parent, RailMarkerIcon icon)
{
    auto* sprite = new WorldBillboardSprite();
    sprite->initWithTexture("Blocks/RailMarkers.png");
    setIcon(*sprite, icon);
    parent->addChild(sprite);
    return sprite;
}

void RailPointNameBillboard::sync(Node* visualRoot, const vec3& worldAnchor, const std::string& text,
                                 RailMarkerIcon icon)
{
    if (!visualRoot)
        return;
    if (!m_marker)
    {
        m_marker = createMarker(visualRoot, icon);
        m_marker->setTouchEnable(false);
        m_icon = icon;
        m_tip = WorldBillboardSprite::createWithColor(vec4::fromRGB(22, 32, 48, 245), {80, 26});
        m_tip->setTouchEnable(false);
        visualRoot->addChild(m_tip);
        m_label = LabelNew::create(FontMgr::shared()->getSmallFont());
        m_label->setWrapWidth(240, 22);
        m_label->showLines(0, 4);
        m_tip->addChild(m_label);
    }
    if (m_icon != icon)
    {
        m_icon = icon;
        setIcon(*m_marker, icon);
    }
    m_anchor = worldAnchor;
    m_marker->setWorldAnchor(worldAnchor);
    m_marker->setOwnerVisible(true);
    m_tip->setWorldAnchor(worldAnchor);
    m_tip->setOwnerVisible(false);
    const std::string caption = icon == RailMarkerIcon::Disconnected ? text + u8" · 未接轨" : text;
    if (m_label->getString() != caption)
    {
        m_label->setString(caption);
        const vec2 size = m_label->getContentSize();
        m_tip->setContentSize(size + vec2(20, 12));
        m_label->setPos2D(-size.x * .5f, size.y * .5f - 14.f);
    }
}

void RailPointNameBillboard::hide()
{
    if (m_marker)
    {
        m_marker->setOwnerVisible(false);
        m_tip->setOwnerVisible(false);
    }
}

} // namespace tzw
