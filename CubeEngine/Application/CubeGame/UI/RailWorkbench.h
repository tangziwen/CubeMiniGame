#pragma once
#include "2D/GUITitledFrame.h"
#include "CubeGame/Editor/EditorController.h"
#include "CubeGame/Rail/RailTrain.h"
#include "CubeGame/WorldStorage.h"
#include <utility>
#include <vector>

namespace tzw
{
class InspectPanel;
class LabelNew;
class RailWorkbench
{
  public:
    RailWorkbench(EditorController& editor, InspectPanel& inspect);
    void tools(GUIWindow& fields);
    void parameters(GUIWindow& fields);
    void update(bool visible);
    void reset();
    bool stopFollowing();
    void updateView();
    void invalidate()
    {
        m_lines->invalidate();
        m_trains->invalidate();
    }
    void refreshRunningTrains();
    void setChangeAction(std::function<void()> action)
    {
        m_refresh = action;
        m_lines->setChangeAction(action);
        m_trains->setChangeAction(action);
    }

  private:
    void lines(GUIWindow& fields);
    void trains(GUIWindow& fields);
    void tool(GUIWindow& fields, std::string label, RailEditorState state);
    EditorController& m_editor;
    InspectPanel& m_inspect;
    GUIWindow* m_lines = GUIWindow::create(u8"线路", {278, 420}, GUIDock::TopLeft, 1110);
    GUIWindow* m_trains = GUIWindow::create(u8"车辆", {300, 380}, GUIDock::TopRight, 1120);
    bool m_linesOpen = false, m_trainsOpen = false, m_creating = false;
    void follow(int id, bool cab);
    CameraBookmarks m_savedCamera;
    int m_follow = InvalidRailTrainId;
    bool m_cab = false;
    unsigned m_revision = 0;
    std::function<void()> m_refresh;
    size_t m_controlCount = 0;
    int m_carriages = 0;
    std::vector<std::pair<RailTrainId, LabelNew*>> m_trainStatus;
};
}
