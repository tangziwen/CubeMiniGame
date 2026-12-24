#pragma once

#include "ScenerySystem.h"

namespace tzw
{
class SceneryGizmo;
class Node;
class LinePrimitive;

enum class SceneryPreview { Free, Snapped, Blocked };

class SceneryVisuals
{
  public:
    explicit SceneryVisuals(Node* parent);
    ~SceneryVisuals();
    SceneryVisuals(const SceneryVisuals&) = delete;
    SceneryVisuals& operator=(const SceneryVisuals&) = delete;
    void update(const ScenerySystem& system, const std::vector<int>& highlighted);
    void updatePreview(const ScenerySystem& system, const SceneryDefinition* definition, int source,
                       SceneryPose pose, SceneryPreview style);
    void updateFootprint(const SceneryDefinition& definition, const std::vector<SceneryPose>& poses,
                         SceneryPose end, const std::vector<bool>& blocked);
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
    SceneryPreview m_previewStyle = SceneryPreview::Free;
    int m_previewSource = 0;
    unsigned m_previewRevision = 0;
    LinePrimitive* m_gizmo = nullptr;
    float m_selectionTop = 0;
    LinePrimitive* m_selection = nullptr;
    LinePrimitive* m_footprint = nullptr;
    std::string m_footprintId;
    SceneryPose m_first, m_last;
    std::vector<bool> m_blockedCells;
    LinePrimitive* m_grid = nullptr;
    float m_step = 0;
};
}
