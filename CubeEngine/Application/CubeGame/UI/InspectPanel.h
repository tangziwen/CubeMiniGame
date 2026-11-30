#ifndef TZW_INSPECT_PANEL_H
#define TZW_INSPECT_PANEL_H

#include "CubeGame/Rail/RailInspectTarget.h"

#include "2D/GUITitledFrame.h"
#include <string>

namespace tzw
{

class RailSystem;

class InspectPanel
{
public:
    InspectPanel();
    void update(bool visible);
    void invalidate()
    {
        m_panel->invalidate();
    }
    void setChangeAction(std::function<void()> action)
    {
        m_panel->setChangeAction(std::move(action));
    }
    void open();
    void close();
    bool isOpen() const;
    void inspect(const RailInspectTarget& target, RailSystem* railSystem);
    const RailInspectTarget& target() const;
    bool isInspecting(const RailInspectTarget& target) const;
    void clearTarget(RailSystem* railSystem);

private:
    LabelNew* m_placementLabel = nullptr;
    LabelNew* m_runningLabel = nullptr;
    LabelNew* m_speedLabel = nullptr;
    LabelNew* m_poseLabel = nullptr;
    float m_untilRefresh = 0;
    void refreshTrain();
    void applyTargetOutline(RailSystem* railSystem, const RailInspectTarget& target, bool enabled);
    void clearTargetOutline(RailSystem* railSystem);
    bool targetExists(RailSystem* railSystem) const;

    RailInspectTarget m_target;
    RailInspectTarget m_outlinedTarget;
    bool m_isOpen = false;
    GUIWindow* m_panel = GUIWindow::create(u8"检查对象", {290, 320}, GUIDock::Right, 1140);
};

} // namespace tzw

#endif // TZW_INSPECT_PANEL_H
