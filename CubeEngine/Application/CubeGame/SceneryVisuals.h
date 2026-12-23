#pragma once

#include "ScenerySystem.h"

namespace tzw
{
class SceneryGizmo;
class Node;
class LinePrimitive;

class SceneryVisuals
{
  public:
    explicit SceneryVisuals(Node* parent);
    ~SceneryVisuals();
    SceneryVisuals(const SceneryVisuals&) = delete;
    SceneryVisuals& operator=(const SceneryVisuals&) = delete;
    void update(const ScenerySystem& system, const std::vector<int>& highlighted);
    void updatePreview(const ScenerySystem& system, const SceneryDefinition* definition, int source,
                       SceneryPose pose, bool snapped);
    float selectionTop() const { return m_selectionTop; }
    void updateGizmo(const SceneryGizmo* gizmo);
    void updateGrid(SceneryPose origin, float step);

  private:
    Node* m_root;
    std::map<int, Node*> m_objects;
    unsigned m_revision = 0;
    std::vector<int> m_highlighted;
    Node* m_preview = nullptr;
    std::string m_previewId;
    bool m_snapped = false;
    int m_previewSource = 0;
    unsigned m_previewRevision = 0;
    LinePrimitive* m_gizmo = nullptr;
    float m_selectionTop = 0;
    LinePrimitive* m_selection = nullptr;
    LinePrimitive* m_grid = nullptr;
    float m_step = 0;
};
}
