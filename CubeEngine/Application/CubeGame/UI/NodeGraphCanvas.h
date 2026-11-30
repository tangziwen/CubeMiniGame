#pragma once

#include "Event/Event.h"
#include "2D/GUILayout.h"
#include <functional>
#include <vector>

namespace tzw
{
class GameNodeEditor;
class Node;
class Sprite;
class LabelNew;
struct GraphNode;
struct NodeAttr;

class NodeGraphCanvas : public EventListener
{
  public:
    void update(GameNodeEditor* graph, const GUILayoutRect& workspace);
    void invalidate()
    {
        m_dirty = true;
    }
    std::function<void()> selectionChanged;
    bool onMousePress(int button, vec2 gui) override;
    bool onMouseMove(vec2 gui) override;
    bool onMouseRelease(int button, vec2 gui) override;
    bool onScroll(vec2 offset) override;

  private:
    struct Card
    {
        Node* root;
        Sprite* body;
        Sprite* header;
        LabelNew* title;
        std::vector<LabelNew*> pins;
    };
    void render();
    void notifySelection();
    vec2 toScreen(vec2 graphPosition) const;
    vec2 toGraph(vec2 position) const;
    GraphNode* nodeAt(vec2 graphPosition) const;
    NodeAttr* pinAt(GraphNode& node, vec2 graphPosition) const;
    vec2 pinPosition(NodeAttr& pin) const;
    GameNodeEditor* m_graph = nullptr;
    Node *m_layer = nullptr, *m_root = nullptr, *m_wires = nullptr;
    std::vector<Card> m_cards;
    std::vector<Sprite*> m_segments;
    vec2 m_screen, m_pan, m_previous;
    float m_zoom = 1;
    int m_button = -1, m_dragNode = -1;
    unsigned m_revision = 0;
    bool m_dirty = true;
};
}
