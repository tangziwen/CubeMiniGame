#pragma once

#include "2D/GUITitledFrame.h"
#include "CubeGame/Editor/EditorController.h"
#include "CubeGame/UI/InspectPanel.h"
#include "CubeGame/UI/RailWorkbench.h"

namespace tzw
{
class EditorPanel : public EventListener
{
  public:
    EditorPanel();
    void updateUI(bool visible);
    void onFrameUpdate(float delta) override;
    bool onKeyRelease(int keyCode) override;
    bool onMousePress(int button, vec2 pos) override;
    bool onMouseMove(vec2 pos) override;
    bool onMouseRelease(int button, vec2 pos) override;
    void prepare();

  private:
    void invalidate();
    void toggleBulldozer();
    void tools(GUIWindow& fields);
    void parameters(GUIWindow& fields);
    void camera(GUIWindow& fields);
    EditorController m_editorController;
    InspectPanel m_inspectPanel;
    RailWorkbench m_rail{m_editorController, m_inspectPanel};
    GUIWindow* m_tools = GUIWindow::create(u8"建造工作台", {220, 360}, GUIDock::BottomLeft, 1040);
    GUIWindow* m_parameters = GUIWindow::create(u8"工具参数", {270, 335}, GUIDock::BottomRight, 1050);
    GUIWindow* m_camera = GUIWindow::create(u8"镜头", {220, 112}, GUIDock::TopLeft, 1030);
    float m_liveElapsed = 0;
};
}
