#include "InspectPanel.h"
#include "BuilderFeedback.h"

#include <cmath>
#include "2D/NotificationSystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/Editor/EditorController.h"
#include "CubeGame/GamePart.h"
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
    NotificationSystem::shared()->push(u8"名称不能为空", NotificationLevel::Warning);
}
}

InspectPanel::InspectPanel(EditorController& editor) : m_editor(editor)
{
    m_panel->setCloseAction([this]
    {
        m_editor.scenery().selected = 0;
        close();
    });
    m_panel->setContent(
        [this](GUIWindow& f)
        {
            m_placementLabel = m_runningLabel = m_speedLabel = m_poseLabel = nullptr;
            using Theme = BuilderFeedback::Theme;
            auto title = [&f](Theme theme, const char* type)
            {
                f.setTitle(type);
                f.setTitleStyle(BuilderFeedback::color(theme));
            };
            if (m_editor.scenery().selected && m_sceneryContent)
            {
                const auto* system = GameWorld::shared()->scenery();
                const auto* node = system ? system->find(m_editor.scenery().selected) : nullptr;
                if (node && node->station)
                    title(Theme::Station, u8"车站");
                else
                    title(Theme::Build, node && node->isGroup() ? u8"建筑组" :
                          m_editor.state().inGroup() ? u8"组内部件" : u8"独立物件");
                m_sceneryContent(f);
                return;
            }
            if (m_plant.index >= 0)
            {
                title(Theme::Vegetation, m_plant.kind == PlantKind::Tree ? u8"树木" : u8"草丛");
                f.addButton("plant", u8"种植同类", [this, kind = m_plant.kind]
                {
                    if (m_editor.page() != BuilderPage::Vegetation)
                        m_editor.browse(BuilderPage::Vegetation);
                    m_editor.beginTool();
                    m_editor.state().plantKind = kind;
                    m_editor.state().setMode(EditorMode::PlaceVegetation);
                    m_editor.vegetation().mode = VegetationEditingController::Mode::Single;
                    m_editor.vegetation().mixed = false;
                });
                return;
            }
            if (!m_partName.empty())
            {
                title(Theme::Build, u8"零件");
                f.addNote(m_partName);
                f.addButton("demolish", u8"启用拆除工具", [this] { m_editor.toggleBulldozer(); });
                return;
            }
            auto* rail = GameWorld::shared()->railSystem();
            if (!rail || !targetExists(rail))
            {
                title(Theme::Neutral, u8"未选择对象");
                return;
            }
            if (m_target.kind == RailInspectTargetKind::Track)
            {
                title(Theme::Rail, u8"轨道");
                const auto* segment = rail->network().segment(m_target.segmentId);
                f.setTitle(u8"轨道 #" + std::to_string(segment->id));
                char length[64];
                std::snprintf(length, sizeof(length), u8"长度   %.2f m", segment->cachedLength);
                f.addNote(length);
                auto addPoint = [this](RailPointAction action)
                {
                    if (m_editor.page() != BuilderPage::Rail)
                        m_editor.browse(BuilderPage::Rail);
                    m_editor.beginTool();
                    RailEditorState next;
                    next.domain = RailEditDomain::Point;
                    next.pointAction = action;
                    m_editor.rail().setRailState(m_editor.state(), next);
                };
                const auto impact = rail->trackImpact(segment->id);
                if (!impact.empty())
                    f.addNote(u8"关联" + impact);
                std::vector<GUIChoice> groups;
                for (const auto& station : rail->stationManager().stations())
                    if (station.groupId && rail->canIncludeTrack(station.groupId, segment->id))
                        groups.push_back({std::to_string(station.groupId),station.name,
                            [rail,group=station.groupId,id=segment->id] { rail->includeTrack(group,id); }});
                if (!groups.empty())
                    f.addDropDown("include",u8"整段纳入车站",std::move(groups),"",u8"选择车站");
                f.addButton("point", u8"放置路点", [addPoint] { addPoint(RailPointAction::AddRoutePoint); });
                return;
            }
            if (m_target.kind == RailInspectTargetKind::Train)
            {
                title(Theme::Train, u8"列车");
                auto* train = rail->trainManager().train(m_target.trainId);
                auto* line = rail->lineManager().line(train->lineId);
                f.addNote(train->name);
                f.addNote(std::string(u8"线路   ") + (line ? line->name : u8"未分配"));
                m_placementLabel = &f.addLabel("placement", {});
                m_runningLabel = &f.addLabel("running", {});
                m_speedLabel = &f.addLabel("speed", {});
                f.addNote(u8"车厢数量   " + std::to_string(train->carriageCount));
                m_poseLabel = &f.addLabel("pose", {});
                f.addButton("run", u8"停车 / 继续运行", [this, id = m_target.trainId]
                    { m_editor.rail().toggleTrainRunning(id); });
                refreshTrain();
                return;
            }
            auto target = m_target;
            std::string id, name;
            bool anchored = false;
            if (target.kind == RailInspectTargetKind::Station)
            {
                const auto* station = rail->stationManager().station(target.stationId);
                title(Theme::Station, u8"车站");
                id = "Station #" + std::to_string(station->id);
                name = station->name;
                f.addNote(u8"股道   " + std::to_string(station->platforms.size()));
                if (station->groupId)
                    f.addButton("inspectStation",u8"编辑股道",[this,group=station->groupId]
                    {
                        close();
                        m_editor.scenery().selected = group;
                    });
                const auto* platform = rail->stationManager().firstPlatform(station->id);
                anchored = platform && platform->anchorId != InvalidRailAnchorId;
            }
            else
            {
                const auto* point = rail->routePointManager().routePoint(target.routePointId);
                title(Theme::Rail, u8"路点");
                id = "RoutePoint #" + std::to_string(point->id);
                name = point->name;
                anchored = point->anchorId != InvalidRailAnchorId;
            }
            f.addNote(anchored ? u8"已接轨" : u8"未接轨");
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
    if (m_isOpen && (m_editor.scenery().selected || m_editor.state().mode() != EditorMode::None ||
                     (m_target.isValid() && !targetExists(rail))))
        close();
    visible = visible && m_editor.state().canInspect();
    m_panel->update(visible && (m_isOpen || m_editor.scenery().selected));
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

void InspectPanel::inspect(const BuilderPicking::WorldHit& hit)
{
    if (hit.railObject.isValid() && !isInspecting(hit.railObject))
    {
        inspect(hit.railObject, GameWorld::shared()->railSystem());
        return;
    }
    close();
    if (hit.plant.index >= 0)
    {
        m_plant = hit.plant;
        open();
    }
    else if (hit.part)
    {
        m_partName = u8"零件  " + hit.part->getName();
        open();
    }
}

void InspectPanel::open()
{
    m_isOpen = true;
}

void InspectPanel::close()
{
    m_isOpen = false;
    m_plant = {};
    m_partName.clear();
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
    m_plant = {};
    m_partName.clear();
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
    case RailInspectTargetKind::Track:
        return railSystem->network().segment(m_target.segmentId) != nullptr;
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
