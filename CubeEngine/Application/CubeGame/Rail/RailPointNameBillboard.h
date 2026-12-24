#ifndef TZW_RAIL_POINT_NAME_BILLBOARD_H
#define TZW_RAIL_POINT_NAME_BILLBOARD_H

#include "EngineSrc/Math/vec2.h"
#include "EngineSrc/Math/vec3.h"
#include "EngineSrc/Math/vec4.h"

#include "RailLine.h"
#include "2D/GUILayout.h"
#include <map>
#include <string>

namespace tzw {

class LabelNew;
class Node;
class WorldBillboardSprite;

enum class RailMarkerIcon { Station, Disconnected, RoutePoint, Add, Remove };

struct RailLabelPosition
{
    vec3 anchor;
    vec2 offset;
    int visits = 0;
    vec2 row(int index) const { return offset + vec2(42.f, 30.f * index); }
    vec2 action(int index) const { return offset + vec2(visits ? 82.f : 35.f, 30.f * index); }
};

class RailPointNameBillboard;
class RailLabelLayout
{
public:
    using Key = std::pair<RailLineControlPointKind, int>;
    static Key key(const RailLineControlPoint& point);
    static bool place(vec2 anchor, vec2 size, vec2 viewport, std::vector<GUILayoutRect>& occupied, vec2& offset);
    void arrange(const std::map<Key, RailPointNameBillboard*>& names, const RailLine* line, bool overview);
    const RailLabelPosition* find(Key key) const;

private:
    std::map<Key, RailLabelPosition> m_visible;
};

class RailPointNameBillboard
{
public:
    static WorldBillboardSprite* createMarker(Node* parent, RailMarkerIcon icon);
    void sync(Node* visualRoot, const vec3& worldAnchor, const std::string& text, RailMarkerIcon icon);
    void hide();

private:
    friend class RailLabelLayout;
    vec3 m_anchor;
    RailMarkerIcon m_icon = RailMarkerIcon::Station;
    WorldBillboardSprite* m_marker = nullptr;
    WorldBillboardSprite* m_tip = nullptr;
    LabelNew* m_label = nullptr;
};

} // namespace tzw

#endif // TZW_RAIL_POINT_NAME_BILLBOARD_H
