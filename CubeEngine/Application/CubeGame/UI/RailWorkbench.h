#pragma once
#include "2D/GUITitledFrame.h"
#include "CubeGame/Editor/EditorController.h"
#include "CubeGame/Rail/RailTrain.h"

namespace tzw
{
class InspectPanel;
class RailWorkbench
{
  public:
    RailWorkbench(EditorController& editor, InspectPanel& inspect);
    void tools(GUIWindow& fields);
    void parameters(GUIWindow& fields);
    void update(bool visible);
    void reset();
    void invalidate()
    {
        m_lines->invalidate();
        m_trains->invalidate();
    }
    void refreshRunningTrains()
    {
        if (m_trainsOpen)
            m_trains->invalidate();
    }
    void setChangeAction(std::function<void()> action)
    {
        m_lines->setChangeAction(action);
        m_trains->setChangeAction(action);
    }

  private:
    void lines(GUIWindow& fields);
    void trains(GUIWindow& fields);
    void tool(GUIWindow& fields, std::string label, RailEditorState state);
    EditorController& m_editor;
    InspectPanel& m_inspect;
    GUIWindow* m_lines = GUIWindow::create(u8"线路", {320, 420}, GUIDock::Top, 1110);
    GUIWindow* m_trains = GUIWindow::create(u8"车辆", {300, 380}, GUIDock::TopRight, 1120);
    bool m_linesOpen = false, m_trainsOpen = false, m_creating = false;
    int m_carriages = 0;
};
}
