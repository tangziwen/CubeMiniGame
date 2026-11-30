#include "2D/GUIWindowMgr.h"
#include "NodeGraphCanvas.h"
#include "CubeGame/GameNodeEditor.h"
#include "2D/LabelNew.h"
#include "2D/RetainedUISystem.h"
#include "2D/Sprite.h"
#include "2D/WorldGuiProjector.h"
#include "Engine/Engine.h"
#include "Event/EventMgr.h"
#include "Font/FontMgr.h"
#include <algorithm>
#include <cmath>

namespace tzw
{
namespace
{
constexpr float CardWidth = 210, Header = 32, Row = 24;
const vec4 Body(.10f, .13f, .17f, 1), Head(.20f, .27f, .34f, 1), Highlight(.09f, .42f, .47f, 1),
    Wire(.50f, .85f, .77f, 1);
float height(GraphNode& n)
{
    return Header + Row * std::max(n.getInAttrs().size(), n.getOuAttrs().size()) + 6;
}
Sprite* rectangle(Node* parent, vec4 color)
{
    auto* sprite = Sprite::createWithColor(color, {1, 1});
    parent->addChild(sprite);
    return sprite;
}
LabelNew* label(Node* parent)
{
    auto* text = LabelNew::create(FontMgr::shared()->getSmallFont());
    parent->addChild(text);
    return text;
}
}
vec2 NodeGraphCanvas::toScreen(vec2 p) const
{
    return p * m_zoom + m_pan;
}
vec2 NodeGraphCanvas::toGraph(vec2 p) const
{
    return (p - m_pan) / m_zoom;
}

void NodeGraphCanvas::update(GameNodeEditor* graph, const GUILayoutRect& workspace)
{
    if (!graph)
    {
        if (m_graph)
        {
            m_root->setIsVisible(false);
            m_button = -1;
            m_dragNode = -1;
        }
        m_graph = nullptr;
        return;
    }
    auto* layer = RetainedUISystem::shared()->findOrCreateLayer("windows", 150);
    if (!layer)
        return;
    if (m_layer != layer)
    {
        m_layer = layer;
        m_root = Node::create();
        m_root->setNodeEventPriority(999999);
        m_root->setLocalPriority(1150);
        layer->addChild(m_root);
        m_wires = Node::create();
        m_root->addChild(m_wires);
        m_cards.clear();
        m_segments.clear();
        setIsSwallow(true);
        EventMgr::shared()->addNodeEventPriorityListener(m_root, this);
        m_dirty = true;
    }
    auto screen = Engine::shared()->winSize();
    if (m_graph != graph)
    {
        m_graph = graph;
        m_root->setIsVisible(true);
        m_zoom = 1;
        m_pan = {20, 36};
        auto* first = graph->findNode(graph->m_selected);
        if (!first && !graph->m_gameNodes.empty())
            first = graph->m_gameNodes.front();
        if (first)
            m_pan = m_pan - first->m_origin;
        m_dirty = true;
    }
    if (m_revision != graph->m_revision && selectionChanged)
        selectionChanged();
    if (screen.x != m_screen.x || screen.y != m_screen.y || m_revision != graph->m_revision)
        m_dirty = true;
    m_screen = screen;
    m_revision = graph->m_revision;
    vec2 insert = workspace.origin + workspace.size * .5f;
    insert.x = std::max(workspace.origin.x, insert.x - CardWidth * m_zoom * .5f);
    insert.y = std::max(0.f, screen.y - insert.y - Header * m_zoom);
    graph->m_insertPosition = toGraph(insert);
    if (m_dirty)
        render();
}

vec2 NodeGraphCanvas::pinPosition(NodeAttr& pin) const
{
    auto& node = *pin.m_parent;
    bool input = pin.type == NodeAttr::Type::INPUT_ATTR;
    int index = input ? node.getInputAttrLocalIndexByGid(pin.gID) : node.getOutputAttrLocalIndexByGid(pin.gID);
    return node.m_origin + vec2(input ? 6 : CardWidth - 6, Header + (index + .5f) * Row);
}
void NodeGraphCanvas::render()
{
    m_dirty = false;
    size_t used = 0;
    auto segment = [&](vec2 from, vec2 to)
    {
        if (used == m_segments.size())
            m_segments.push_back(rectangle(m_wires, Wire));
        auto* line = m_segments[used++];
        auto delta = to - from;
        auto center = (from + to) * .5f;
        line->setContentSize({delta.length(), 2});
        line->setPos2D(center.x, m_screen.y - center.y);
        line->setRotateE(0, 0, std::atan2(delta.y, delta.x) * 57.2957795f);
        line->setIsVisible(true);
    };
    for (auto& link : m_graph->m_links)
    {
        auto* out = m_graph->findAttr(link.InputId);
        auto* in = m_graph->findAttr(link.OutputId);
        if (out && in)
            segment(toScreen(pinPosition(*out)), toScreen(pinPosition(*in)));
    }
    if (auto* out = m_graph->findAttr(m_graph->m_output))
        segment(toScreen(pinPosition(*out)), m_previous);
    for (; used < m_segments.size(); ++used)
        m_segments[used]->setIsVisible(false);

    size_t i = 0;
    for (auto* node : m_graph->m_gameNodes)
    {
        if (i == m_cards.size())
        {
            auto* root = Node::create();
            m_root->addChild(root);
            m_cards.push_back({root, rectangle(root, Body), rectangle(root, Head), label(root), {}});
        }
        auto& card = m_cards[i++];
        auto p = toScreen(node->m_origin);
        card.root->setIsVisible(true);
        card.root->setScale(m_zoom, m_zoom, 1);
        card.root->setPos2D(p.x, m_screen.y - p.y);
        float h = height(*node);
        card.body->setContentSize({CardWidth, h});
        card.body->setPos2D(CardWidth / 2, -h / 2);
        card.header->setContentSize({CardWidth, Header});
        card.header->setPos2D(CardWidth / 2, -Header / 2);
        card.header->setColor(m_graph->m_selected == node->m_nodeID ? Highlight
                                                                    : vec4(node->getNodeColor() * .45f, 1));
        card.title->setString(node->name + "   #" + std::to_string(node->m_nodeID));
        card.title->setPos2D(8, -21);
        size_t usedPins = 0;
        auto pins = [&](const std::vector<NodeAttr*>& list, bool input)
        {
            for (auto* pin : list)
            {
                if (usedPins == card.pins.size())
                    card.pins.push_back(label(card.root));
                auto* text = card.pins[usedPins++];
                text->setIsVisible(true);
                text->setString(input ? "< " + pin->m_name : pin->m_name + " >");
                text->setColor(pin->gID == m_graph->m_output ? Wire : vec4(1, 1, 1, 1));
                float width = text->getContentSize().x;
                float scale = std::min(1.f, (CardWidth / 2 - 8) / std::max(width, 1.f));
                text->setScale(scale, scale, 1);
                text->setPos2D(input ? 4 : CardWidth - 4 - width * scale,
                               -(pinPosition(*pin).y - node->m_origin.y) - 5);
            }
        };
        pins(node->getInAttrs(), true);
        pins(node->getOuAttrs(), false);
        for (; usedPins < card.pins.size(); ++usedPins)
            card.pins[usedPins]->setIsVisible(false);
    }
    for (; i < m_cards.size(); ++i)
        m_cards[i].root->setIsVisible(false);
}
GraphNode* NodeGraphCanvas::nodeAt(vec2 p) const
{
    for (auto it = m_graph->m_gameNodes.rbegin(); it != m_graph->m_gameNodes.rend(); ++it)
    {
        auto q = p - (*it)->m_origin;
        if (q.x >= 0 && q.x < CardWidth && q.y >= 0 && q.y < height(**it))
            return *it;
    }
    return nullptr;
}
NodeAttr* NodeGraphCanvas::pinAt(GraphNode& node, vec2 p) const
{
    auto q = p - node.m_origin;
    if (q.y < Header)
        return nullptr;
    auto& pins = q.x < CardWidth / 2 ? node.getInAttrs() : node.getOuAttrs();
    auto row = static_cast<size_t>((q.y - Header) / Row);
    return row < pins.size() ? pins[row] : nullptr;
}
void NodeGraphCanvas::notifySelection()
{
    m_dirty = true;
    if (selectionChanged)
        selectionChanged();
}
bool NodeGraphCanvas::onMousePress(int button, vec2 gui)
{
    vec2 screen = WorldGuiProjector::screenToGui(gui);
    if (!m_graph || GUIWindowMgr::shared()->coversScreenPoint(screen))
        return false;
    m_button = button;
    m_previous = screen;
    m_dragNode = -1;
    if (button == TZW_MOUSE_BUTTON_LEFT)
    {
        auto p = toGraph(screen);
        auto* node = nodeAt(p);
        m_graph->m_selected = node ? node->m_nodeID : -1;
        if (auto* pin = node ? pinAt(*node, p) : nullptr)
        {
            if (pin->type == NodeAttr::Type::OUTPUT_ATTR)
                m_graph->m_output = pin->gID;
            else
                m_graph->connectOutputTo(*pin);
        }
        else if (node)
            m_dragNode = node->m_nodeID;
        else
            m_graph->m_output = -1;
        notifySelection();
    }
    return true;
}
bool NodeGraphCanvas::onMouseMove(vec2 gui)
{
    if (!m_graph)
        return false;
    auto screen = WorldGuiProjector::screenToGui(gui);
    auto delta = screen - m_previous;
    m_previous = screen;
    if (m_button < 0 && m_graph->m_output < 0)
        return false;
    if (auto* node = m_graph->findNode(m_dragNode))
        node->m_origin += delta / m_zoom;
    else if (m_button >= 0 && (m_button != TZW_MOUSE_BUTTON_LEFT || m_graph->m_selected < 0))
        m_pan += delta;
    m_dirty = true;
    return m_button >= 0;
}
bool NodeGraphCanvas::onMouseRelease(int button, vec2 gui)
{
    if (!m_graph || m_button != button)
        return false;
    m_button = -1;
    m_dragNode = -1;
    auto p = toGraph(WorldGuiProjector::screenToGui(gui));
    if (m_graph->m_output >= 0 && button == TZW_MOUSE_BUTTON_LEFT)
        if (auto* node = nodeAt(p))
            if (auto* pin = pinAt(*node, p); pin && pin->type == NodeAttr::Type::INPUT_ATTR)
                m_graph->connectOutputTo(*pin);
    notifySelection();
    return true;
}
bool NodeGraphCanvas::onScroll(vec2 offset)
{
    auto cursor = Engine::shared()->getMousePos();
    if (!m_graph || GUIWindowMgr::shared()->coversScreenPoint(cursor))
        return false;
    auto anchor = toGraph(cursor);
    m_zoom = std::clamp(m_zoom * std::pow(1.15f, offset.y), .35f, 2.5f);
    m_pan = cursor - anchor * m_zoom;
    m_dirty = true;
    return true;
}
}
