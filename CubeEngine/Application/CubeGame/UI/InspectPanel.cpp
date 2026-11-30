#include "InspectPanel.h"

#include <cmath>
#include "2D/NotificationSystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/Rail/RailSystem.h"

#include <cstdio>

namespace tzw
{

namespace
{
const vec4 InspectOutlineColor(1.0f, 0.82f, 0.16f, 1.0f);

const char* placementModeText(RailTrainPlacementMode mode)
{
    switch (mode)
    {
    case RailTrainPlacementMode::OnLine:
        return u8"线路上";
    case RailTrainPlacementMode::Detached:
        return u8"脱离线路";
    case RailTrainPlacementMode::Unplaced:
    default:
        return u8"未放置";
    }
}

void pushInvalidNameNotification()
{
    NotificationSystem::shared()->push("name cannot be empty", NotificationLevel::Warning);
}
}

InspectPanel::InspectPanel()
{
    m_panel->setCloseAction([this] { close(); });
    m_panel->setContent(
        [this](GUIWindow& f)
        {
            m_placementLabel = m_runningLabel = m_speedLabel = m_poseLabel = nullptr;
            auto* rail = GameWorld::shared()->railSystem();
            if (!rail || !targetExists(rail))
            {
                f.addNote(u8"未选择对象");
                return;
            }
            if (m_target.kind == RailInspectTargetKind::Train)
            {
                auto* train = rail->trainManager().train(m_target.trainId);
                auto* line = rail->lineManager().line(train->lineId);
                f.addNote(train->name);
                f.addNote(std::string(u8"线路   ") + (line ? line->name : u8"未分配"));
                m_placementLabel = &f.addLabel("placement", {});
                m_runningLabel = &f.addLabel("running", {});
                m_speedLabel = &f.addLabel("speed", {});
                f.addNote(u8"车厢数量   " + std::to_string(train->carriageCount));
                m_poseLabel = &f.addLabel("pose", {});
                refreshTrain();
                return;
            }
            auto target = m_target;
            std::string id, name;
            bool anchored = false;
            if (target.kind == RailInspectTargetKind::Station)
            {
                const auto* station = rail->stationManager().station(target.stationId);
                id = "Station #" + std::to_string(station->id);
                name = station->name;
                f.addNote(id);
                f.addNote(u8"平台数量   " + std::to_string(station->platforms.size()));
                const auto* platform = rail->stationManager().firstPlatform(station->id);
                anchored = platform && platform->anchorId != InvalidRailAnchorId;
            }
            else
            {
                const auto* point = rail->routePointManager().routePoint(target.routePointId);
                id = "RoutePoint #" + std::to_string(point->id);
                name = point->name;
                f.addNote(id);
                anchored = point->anchorId != InvalidRailAnchorId;
            }
            f.addNote(anchored ? u8"锚点有效" : u8"锚点无效");
            f.addTextInput(id, u8"名称", name,
                           [this, target](const std::string& value)
                           {
                               if (!isInspecting(target))
                                   return;
                               auto* rail = GameWorld::shared()->railSystem();
                               if (!rail || !targetExists(rail))
                                   return;
                               if (value.empty())
                               {
                                   pushInvalidNameNotification();
                                   return;
                               }
                               if (target.kind == RailInspectTargetKind::Station)
                                   rail->renameStation(target.stationId, value);
                               else
                                   rail->renameRoutePoint(target.routePointId, value);
                           });
        });
}
void InspectPanel::update(bool visible)
{
    auto* rail = GameWorld::shared()->railSystem();
    if (m_target.isValid() && !targetExists(rail))
        clearTarget(rail);
    m_panel->update(visible && m_isOpen);
    if (visible && m_isOpen && m_target.kind == RailInspectTargetKind::Train)
    {
        m_untilRefresh -= Engine::shared()->deltaTime();
        if (m_untilRefresh <= 0)
        {
            refreshTrain();
            m_untilRefresh = 0.15f;
        }
    }
}
void InspectPanel::refreshTrain()
{
    auto* rail = GameWorld::shared()->railSystem();
    auto* train = rail ? rail->trainManager().train(m_target.trainId) : nullptr;
    if (!train || !m_speedLabel)
        return;
    m_placementLabel->setString(std::string(u8"位置   ") + placementModeText(train->placementMode));
    std::string running = train->isManuallyStopped ? u8"手动停车" : train->active ? u8"运行" : u8"停止";
    if (train->isDwelling)
        running += u8"   停靠剩余 " + std::to_string(int(std::ceil(train->dwellRemainingSeconds))) + "s";
    m_runningLabel->setString(running);
    char speed[64];
    std::snprintf(speed, sizeof(speed), u8"速度   %.2f", train->speed);
    m_speedLabel->setString(speed);
    m_poseLabel->setString(train->pose.valid ? u8"位置有效" : u8"位置无效");
}

void InspectPanel::open()
{
    m_isOpen = true;
}

void InspectPanel::close()
{
    m_isOpen = false;
    clearTargetOutline(GameWorld::shared()->railSystem());
    invalidate();
    m_target = RailInspectTarget();
}

bool InspectPanel::isOpen() const
{
    return m_isOpen;
}

const RailInspectTarget& InspectPanel::target() const
{
    return m_target;
}

bool InspectPanel::isInspecting(const RailInspectTarget& target) const
{
    return m_target.isValid() && m_target.equals(target);
}

void InspectPanel::clearTarget(RailSystem* railSystem)
{
    clearTargetOutline(railSystem);
    invalidate();
    m_target = RailInspectTarget();
}

void InspectPanel::inspect(const RailInspectTarget& target, RailSystem* railSystem)
{
    clearTargetOutline(railSystem);
    invalidate();
    m_target = target;
    m_untilRefresh = 0;
    applyTargetOutline(railSystem, m_target, true);
    m_outlinedTarget = m_target;
    open();
}

void InspectPanel::applyTargetOutline(RailSystem* railSystem, const RailInspectTarget& target, bool enabled)
{
    if (!railSystem || !target.isValid())
    {
        return;
    }

    switch (target.kind)
    {
    case RailInspectTargetKind::Train:
        railSystem->setTrainOutline(target.trainId, enabled, InspectOutlineColor);
        break;
    case RailInspectTargetKind::Station:
        railSystem->setStationOutline(target.stationId, enabled, InspectOutlineColor);
        break;
    case RailInspectTargetKind::RoutePoint:
        railSystem->setRoutePointOutline(target.routePointId, enabled, InspectOutlineColor);
        break;
    case RailInspectTargetKind::None:
    default:
        break;
    }
}

void InspectPanel::clearTargetOutline(RailSystem* railSystem)
{
    if (!railSystem || !m_outlinedTarget.isValid())
    {
        return;
    }
    applyTargetOutline(railSystem, m_outlinedTarget, false);
    m_outlinedTarget = RailInspectTarget();
}

bool InspectPanel::targetExists(RailSystem* railSystem) const
{
    if (!railSystem)
    {
        return false;
    }

    switch (m_target.kind)
    {
    case RailInspectTargetKind::Train:
        return railSystem->trainManager().train(m_target.trainId) != nullptr;
    case RailInspectTargetKind::Station:
        return railSystem->stationManager().station(m_target.stationId) != nullptr;
    case RailInspectTargetKind::RoutePoint:
        return railSystem->routePointManager().routePoint(m_target.routePointId) != nullptr;
    case RailInspectTargetKind::None:
    default:
        return false;
    }
}

} // namespace tzw
