#pragma once

#include "2D/GUIFrame.h"
#include "BuilderFeedback.h"
#include "CubeGame/Editor/SceneryEditingController.h"

namespace tzw
{
class LabelNew;
class BuilderOverlay : public GUIFrame
{
  public:
    void update(bool editingGroup, const std::vector<SceneryEditingController::SocketMarker>& markers);
    void updateBanner(BuilderFeedback::Tool tool);
    void setRenderRect() override;

  private:
    GUIFrame* m_banner = nullptr;
    GUIFrame* m_category = nullptr;
    LabelNew* m_categoryText = nullptr;
    LabelNew* m_action = nullptr;
    BuilderFeedback::Theme m_theme = BuilderFeedback::Theme::Neutral;
    bool m_editingGroup = false;
    std::vector<GUIFrame*> m_sockets;
    GUIFrame* m_activeSocket = nullptr;
};
}
