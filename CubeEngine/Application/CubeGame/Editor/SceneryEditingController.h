#pragma once

#include "CubeGame/ScenerySystem.h"
#include "SceneryGizmo.h"
#include <chrono>

namespace tzw
{
class Camera;
class TerrainEditSystem;
struct EditorState;
struct SceneryPlacement
{
    SceneryPose pose;
    bool valid = false;
    int socketOwner = 0, socketIndex = -1;
};

class SceneryEditingController
{
  public:
    struct Destination
    {
        int group = 0;
        bool create = false;
    };
    enum class Brush { Single, Row, Rectangle };
    SceneryGizmo gizmo;
    bool beginGizmo(const EditorState& state, vec2 cursor);
    int selected = 0;
    bool smartGrouping = true;
    Brush brush = Brush::Single;
    std::string definition;
    int material = 0, tint = 0;
    float step = .5f, yaw = 0, height = 0;
    bool free = false, shift = false, fixedLevel = false;
    bool drawing = false, hasStart = false;
    struct SocketMarker
    {
        vec2 screen;
        bool active;
    };
    std::vector<SocketMarker> socketMarkers;
    SceneryPlacement preview;
    bool previewBlocked = false;
    std::string demolitionLabel, placementHint;
    void cancel();
    void choose(EditorState& state, const std::string& id);
    bool enter(EditorState& state, const ScenerySystem& system, int group);
    void leave(EditorState& state, ScenerySystem& system);
    void inspect(EditorState& state, const ScenerySystem& system, int leaf);
    bool transformSelection(const EditorState& state, ScenerySystem& system, vec3 worldPosition,
                            const SceneryPose* snapped = nullptr);
    void deleteSelection(EditorState& state, ScenerySystem& system);
    bool removeMember(EditorState& state, ScenerySystem& system, int member, bool detach);
    bool assign(EditorState& state, ScenerySystem& system, int leaf);
    Destination destination(const EditorState& state, const ScenerySystem& system, int socketOwner, const SceneryPose* pose = nullptr) const;
    int stamp(const EditorState& state, ScenerySystem& system, SceneryPose pose, int socketOwner = 0);
    void updatePreview(const EditorState& state, bool editing);
    bool click(EditorState& state, vec2 cursor);
    void drag(const EditorState& state, vec2 cursor);
    SceneryPlacement snapSocket(const ScenerySystem& system, const TerrainEditSystem& terrain, Camera& camera,
                                 vec2 cursor, const SceneryDefinition& def, float targetYaw, int moving = 0,
                                 std::vector<SocketMarker>* markers = nullptr) const;
    static SceneryPose gridPose(SceneryPose root, vec3 ground, float step, float yaw);
    static SceneryPose joinSockets(SceneryPose target, SceneryPose source);
    static std::vector<SceneryPose> footprint(SceneryPose root, SceneryPose first, SceneryPose last,
                                               float step, Brush mode);

  private:
    int placeChecked(const EditorState& state, ScenerySystem& system, const SceneryDefinition& def,
                     SceneryPose pose, int socketOwner);
    SceneryPose gizmoAnchor(const EditorState& state, const ScenerySystem& system, float top) const;
    SceneryPlacement solve(const EditorState& state, const ScenerySystem& system, const TerrainEditSystem& terrain,
                            vec2 cursor);
    std::chrono::steady_clock::time_point m_lastClick;
    int m_lastGroup = 0;
    SceneryPose m_start;
    unsigned m_batchRevision = 0;
    vec3 m_batchEnd;
    std::vector<bool> m_blockedCells;
    vec3 m_lastStamp;
};
}
