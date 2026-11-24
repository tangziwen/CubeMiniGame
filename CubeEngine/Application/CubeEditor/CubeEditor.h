#ifndef TZW_CUBE_EDITOR_H
#define TZW_CUBE_EDITOR_H

#include "Rendering/GameViewport.h"
#include <vector>

struct ImGuiContext;

namespace tzw
{
class Node;
class Scene;

class CubeEditor : public GameViewport
{
public:
    ~CubeEditor() override;
    void updateLayout(vec2 framebufferSize) override;
    ImDrawData* drawHost(Scene* scene, DeviceTexture* gameFrame) override;

private:
    void drawObjectsPanel();
    void drawNode(Node* node);
    void drawViewPanel(DeviceTexture* gameFrame);
    void drawDetailPanel();
    Node* selectedNode() const;

    enum class Divider { None, Left, Right, Bottom };
    Divider m_drag = Divider::None;
    Divider m_hover = Divider::None;
    Divider dividerAt(vec2 pos) const;
    void onHostButton(int button, bool down, vec2 pos) override;
    void applyDrag(vec2 mouse, vec2 size);
    float m_dragOffset = 0;
    float m_leftFraction = 0.19f;
    float m_rightFraction = 0.79f;
    float m_topFraction = 0.78f;
    float m_left = 0;
    float m_right = 0;
    float m_top = 0;
    ImGuiContext* m_context = nullptr;
    Scene* m_scene = nullptr;
    // Validate the path from the live root before accessing a selected runtime node.
    std::vector<Node*> m_selection;
};
}
#endif
