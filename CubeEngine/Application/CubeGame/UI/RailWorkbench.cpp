#include "RailWorkbench.h"
#include "CubeGame/UI/InspectPanel.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/Rail/RailSystem.h"
#include "CubeGame/Rail/RailLineVisualStyle.h"
#include <cmath>

namespace tzw
{
namespace
{
std::string controlName(RailSystem& rail, const RailLineControlPoint& point)
{
    if (point.kind == RailLineControlPointKind::Station)
    {
        auto* station = rail.stationManager().station(point.stationId);
        return station ? station->name : u8"缺失站点";
    }
    auto* route = rail.routePointManager().routePoint(point.routePointId);
    return route ? route->name : u8"缺失路点";
}
RailEditorState lineTool(RailLineAction action)
{
    RailEditorState state;
    state.domain = RailEditDomain::Line;
    state.lineAction = action;
    return state;
}
}
RailWorkbench::RailWorkbench(EditorController& editor, InspectPanel& inspect)
    : m_editor(editor), m_inspect(inspect)
{
    m_lines->setContent([this](GUIWindow& f) { lines(f); });
    m_lines->setCloseAction([this] { m_linesOpen = false; });
    m_trains->setContent([this](GUIWindow& f) { trains(f); });
    m_trains->setCloseAction([this] { m_trainsOpen = false; });
}
void RailWorkbench::reset()
{
    m_linesOpen = m_trainsOpen = m_creating = false;
}
void RailWorkbench::update(bool visible)
{
    m_lines->update(visible && m_linesOpen);
    m_trains->update(visible && m_trainsOpen);
    if (auto* rail = GameWorld::shared()->railSystem())
        rail->setLineOverviewVisible(visible && m_linesOpen);
}
void RailWorkbench::tool(GUIWindow& f, std::string label, RailEditorState next)
{
    bool selected = m_editor.rail().isRailStateSelected(m_editor.state(), next);
    f.addCheckBox(label, label, selected,
                  [this, next](bool checked)
                  {
                      if (!checked)
                          m_editor.state().clear();
                      else
                          m_editor.rail().setRailState(m_editor.state(), next);
                  });
}
void RailWorkbench::tools(GUIWindow& f)
{
    RailEditorState state;
    state.domain = RailEditDomain::Track;
    state.trackAction = RailTrackAction::AddTrack;
    tool(f, u8"增加铁轨", state);
    state = {};
    state.domain = RailEditDomain::Point;
    state.pointAction = RailPointAction::AddStation;
    tool(f, u8"创建站点", state);
    state.pointAction = RailPointAction::AddRoutePoint;
    tool(f, u8"创建路点", state);
    f.addButton("lines", u8"线路面板", [this] { m_linesOpen = true; });
    f.addButton("trains", u8"车辆面板", [this] { m_trainsOpen = true; });
    f.addButton("inspect", u8"检查对象", [this] { m_inspect.open(); });
}
void RailWorkbench::lines(GUIWindow& f)
{
    auto* rail = GameWorld::shared()->railSystem();
    if (!rail)
        return;
    auto& manager = rail->lineManager();
    f.addButton("create", u8"创建线路", [this] { m_editor.rail().createLine(); });
    f.addButton("delete", u8"删除所选线路", [this] { m_editor.rail().deleteSelectedLine(); })
        .setEnable(manager.line(manager.selectedLineId()) && !m_editor.state().rail.isLineControlEditState());
    f.addButton("cancel", u8"取消预览", [this] { m_editor.rail().cancelLinePreview(m_editor.state()); });
    std::vector<GUIChoice> lines;
    for (const auto& line : manager.lines())
    {
        auto id = line.id;
        auto label =
            line.name + (line.isUsable ? u8"  可用 " + std::to_string(int(line.totalLength)) + "m" : u8"  不可用");
        label += u8"   控制点 " + std::to_string(line.controlPoints.size());
        GUIChoice choice{std::to_string(id), label, [this, id] { m_editor.rail().selectLine(id); }};
        choice.textColor = railLineColor(id);
        lines.push_back(std::move(choice));
    }
    f.addList("lines", std::move(lines), std::to_string(manager.selectedLineId()));
    auto* selected = manager.line(manager.selectedLineId());
    if (!selected)
    {
        f.addNote(u8"先创建或选择一条线路");
        return;
    }
    if (!selected->isUsable)
        f.addNote(selected->invalidReason);
    f.addButton("edit", u8"编辑 " + selected->name, [this]
                { m_editor.rail().setRailState(m_editor.state(), lineTool(RailLineAction::AddControlPoint)); });
    for (const auto& p : selected->controlPoints)
        f.addNote(controlName(*rail, p) +
                  (p.isResolved ? "   " + std::to_string(int(p.distanceOnLine)) + "m" : ""));
    f.addNote(u8"添加控制点");
    std::vector<GUIChoice> targets;
    for (const auto& station : rail->stationManager().stations())
        targets.push_back({"station" + std::to_string(station.id), station.name,
                           [this, id = station.id] { m_editor.rail().addStationToSelectedLine(id); }});
    for (const auto& point : rail->routePointManager().routePoints())
        targets.push_back({"point" + std::to_string(point.id), point.name,
                           [this, id = point.id] { m_editor.rail().addRoutePointToSelectedLine(id); }});
    f.addList("targets", std::move(targets), std::string{});
}
void RailWorkbench::parameters(GUIWindow& f)
{
    auto& state = m_editor.state().rail;
    if (!state.isLineControlEditState())
    {
        if (state.isTrackEditState())
            f.addNote(u8"左键操作轨道，右键取消起点。\n右键拖动查看地形。");
        else
            f.addNote(state.pointAction == RailPointAction::AddStation ? u8"点击轨道创建站点"
                                                                       : u8"点击轨道操作路点");
        return;
    }
    auto* rail = GameWorld::shared()->railSystem();
    if (!rail)
        return;
    auto* line = rail->lineManager().line(rail->lineManager().selectedLineId());
    if (!line)
    {
        f.addNote(u8"先选择线路");
        return;
    }
    f.addNote(line->name);
    tool(f, u8"添加控制点", lineTool(RailLineAction::AddControlPoint));
    tool(f, u8"删除控制点", lineTool(RailLineAction::RemoveControlPoint));
    f.addNote(u8"可在世界中点选站点或路点");
    std::vector<GUIChoice> points;
    for (size_t i = 0; i < line->controlPoints.size(); ++i)
    {
        const auto& p = line->controlPoints[i];
        std::string key = std::to_string(line->id) + "/" + std::to_string(i) + "/" + std::to_string(p.stationId) +
                          "/" + std::to_string(p.routePointId);
        points.push_back({key, u8"移除 " + controlName(*rail, p),
                          [this, i] { m_editor.rail().removeControlPointFromSelectedLine(static_cast<int>(i)); }});
    }
    f.addList("removePoints", std::move(points), std::string{});
}
void RailWorkbench::trains(GUIWindow& f)
{
    auto* rail = GameWorld::shared()->railSystem();
    if (!rail)
        return;
    f.addButton("new", u8"创建列车", [this] { m_creating = !m_creating; });
    if (m_creating)
    {
        f.addSlider(
            "cars", u8"车厢数量", float(m_carriages), 0, 12, [this](float v) { m_carriages = int(std::round(v)); },
            0);
        f.addButton("confirm", u8"确认创建",
                    [this]
                    {
                        m_editor.rail().createTrain(m_carriages);
                        m_creating = false;
                    });
    }
    for (const auto& train : rail->trainManager().trains())
    {
        auto id = train.id;
        std::string key = std::to_string(id);
        f.addNote(train.name + u8"   车厢 " + std::to_string(train.carriageCount));
        f.addButton("run" + key, train.isManuallyStopped ? u8"恢复运行" : u8"停车",
                    [this, id] { m_editor.rail().toggleTrainRunning(id); });
        f.addButton("inspect" + key, u8"查看列车",
                    [this, rail, id] { m_inspect.inspect(RailInspectTarget::train(id), rail); });
        f.addButton("delete" + key, u8"删除列车", [this, id] { m_editor.rail().deleteTrain(id); });
        const auto* line = rail->lineManager().line(train.lineId);
        if (train.isDwelling)
            f.addNote(u8"到站停靠 " + std::to_string(int(std::ceil(train.dwellRemainingSeconds))) + "s");
        if (!line)
            f.addNote(train.pose.valid ? u8"未分配线路，停在当前位置" : u8"未分配线路，暂未放置");
        else if (!line->isUsable)
            f.addNote(u8"线路不可用，停在最后有效位置");
        std::vector<GUIChoice> routes;
        for (const auto& choice : rail->lineManager().lines())
            if (choice.isUsable)
                routes.push_back({std::to_string(choice.id), choice.name, [this, id, lineId = choice.id]
                                  { m_editor.rail().assignTrainLine(id, lineId); }});
        f.addDropDown("assign" + key, u8"分配线路", std::move(routes), std::to_string(train.lineId),
                      line ? line->name : u8"未分配");
    }
}
}
