#pragma once

#include "2D/GUITitledFrame.h"
#include "CubeGame/Editor/EditorController.h"
#include "CubeGame/UI/BuilderFeedback.h"
#include "CubeGame/UI/InspectPanel.h"
#include "CubeGame/UI/RailWorkbench.h"

namespace tzw
{
class BuilderOverlay;
class EditorPanel : public EventListener
{
  public:
    EditorPanel();
    void updateUI(bool visible);
    void onFrameUpdate(float delta) override;
    bool hidden() const { return m_editorController.hidden; }
    void toggleCamera() { m_cameraOpen = !m_cameraOpen; }
    bool onKeyPress(int keyCode) override;
    bool onKeyRelease(int keyCode) override;
    bool onMousePress(int button, vec2 pos) override;
    bool onMouseMove(vec2 pos) override;
    bool onMouseRelease(int button, vec2 pos) override;
    void prepare();
    void leaveGroup(bool keepSelection);

  private:
    void invalidate();
    void toggleBulldozer();
    void setSmartGrouping(bool enabled);
    void updatePlacementHint(bool visible);
    BuilderFeedback m_feedback;
    BuilderOverlay* m_overlay = nullptr;
    GUIFrame* m_placementHint = nullptr;
    LabelNew* m_hintText = nullptr;
    using Page = BuilderPage;
    void categories(GUIWindow& fields);
    void tools(GUIWindow& fields);
    void sceneryFields(GUIWindow& fields);
    void closeTools();
    bool m_showGroups = false;
    bool m_cameraOpen = false;
    void parameters(GUIWindow& fields);
    void camera(GUIWindow& fields);
    EditorController m_editorController;
    InspectPanel m_inspectPanel{m_editorController};
    RailWorkbench m_rail{m_editorController, m_inspectPanel};
    GUIWindow* m_categories = GUIWindow::createToolbar({{.5f,0}, {.5f,0}, {0,14}}, {64,58}, 1041);
    GUIWindow* m_tools = GUIWindow::createToolbar({{.5f,0}, {.5f,0}, {0,82}}, {65,54}, 1040);
    GUIWindow* m_groupPanel = GUIWindow::create(u8"正在编辑组", {248, 86}, GUIDock::TopLeft, 1020);
    unsigned m_groupRevision = 0;
    int m_advancedSelection = 0;
    int m_removeStation = 0;
    GUIWindow* m_parameters = GUIWindow::create(u8"工具参数", {252, 444}, GUIDock::Right, 1050);
    GUIWindow* m_camera = GUIWindow::create(u8"镜头", {240, 240}, GUIDock::TopLeft, 1030);
    float m_liveElapsed = 0;
};
}
