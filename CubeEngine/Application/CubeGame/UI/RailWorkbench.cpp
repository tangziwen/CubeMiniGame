#include "RailWorkbench.h"
#include "2D/LabelNew.h"
#include "BuilderToolbar.h"
#include "BuilderFeedback.h"
#include "CubeGame/UI/InspectPanel.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/GameState.h"
#include "Game/EditorCamera.h"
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
        return station ? station->name : point.missingStationLabel();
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
    m_lines->setTitleStyle(BuilderFeedback::color(BuilderFeedback::Theme::Line));
    m_trains->setTitleStyle(BuilderFeedback::color(BuilderFeedback::Theme::Train));
    m_lines->setCloseAction([this]
    {
        m_linesOpen = false;
        m_editor.rail().cancelLinePreview(m_editor.state());
        if (m_refresh)
            m_refresh();
    });
    m_trains->setContent([this](GUIWindow& f) { trains(f); });
    m_trains->setCloseAction([this] { m_trainsOpen = false; });
}
void RailWorkbench::reset()
{
    m_follow = InvalidRailTrainId;
    m_trainStatus.clear();
    m_linesOpen = m_trainsOpen = m_creating = false;
}
void RailWorkbench::follow(int id, bool cab)
{
    auto* player = GameWorld::shared()->getPlayer();
    auto* camera = player ? player->editorCamera() : nullptr;
    if (!camera)
        return;
    if (m_follow == InvalidRailTrainId)
        m_savedCamera.record(0,*camera);
    if (m_linesOpen)
        m_editor.rail().cancelLinePreview(m_editor.state());
    m_linesOpen = false;
    m_follow = id;
    m_cab = cab;
    m_editor.beginTool();
    updateView();
}

bool RailWorkbench::stopFollowing()
{
    if (m_follow == InvalidRailTrainId)
        return false;
    auto* player = GameWorld::shared()->getPlayer();
    if (player && player->editorCamera())
        m_savedCamera.recall(0,*player->editorCamera());
    m_follow = InvalidRailTrainId;
    m_trains->invalidate();
    return true;
}

void RailWorkbench::updateView()
{
    if (m_follow == InvalidRailTrainId)
        return;
    auto* world = GameWorld::shared();
    auto* camera = world->getPlayer() ? world->getPlayer()->editorCamera() : nullptr;
    const auto* train = world->railSystem() ? world->railSystem()->trainManager().train(m_follow) : nullptr;
    if (!camera || !train || !train->pose.valid || !m_editor.state().canInspect() ||
        GameState::shared()->getPlayerMode() != PlayerMode::Builder)
    {
        stopFollowing();
        return;
    }
    const auto& pose = train->pose;
    if (m_cab)
    {
        camera->setMode(EditorCamera::Mode::Free);
        const vec3 eye = pose.position + vec3(0,.63f,0) + pose.tangent*.57f;
        camera->setPos(eye);
        camera->lookAt(eye+pose.tangent*5.f,vec3(0,1,0));
    }
    else
    {
        camera->setMode(EditorCamera::Mode::CityBuilder);
        camera->setCityBuilderView(pose.position,camera->focusDistance());
    }
}

void RailWorkbench::update(bool visible)
{
    if (auto* rail = GameWorld::shared()->railSystem(); rail && rail->stationRevision() != m_revision)
    {
        m_revision = rail->stationRevision();
        invalidate();
    }
    if (visible && m_linesOpen)
    {
        if (auto* rail = GameWorld::shared()->railSystem())
        {
            const auto& manager = rail->lineManager();
            const auto* line = manager.line(manager.selectedLineId());
            // Clicks on world markers bypass the window callbacks.
            const size_t count = line ? line->controlPoints.size() : 0;
            if (count != m_controlCount && m_refresh)
                m_refresh();
            m_controlCount = count;
            if (line && m_editor.state().canInspect())
                rail->setLinePreview(line->id);
        }
    }
    m_lines->update(visible && m_linesOpen);
    m_trains->update(visible && m_trainsOpen);
    if (auto* rail = GameWorld::shared()->railSystem())
    {
        rail->setPointMarkersVisible(visible && m_follow == InvalidRailTrainId);
        rail->setLineOverviewVisible(visible && m_linesOpen);
    }
}
void RailWorkbench::tool(GUIWindow& f, std::string label, RailEditorState next)
{
    bool selected = m_editor.rail().isRailStateSelected(m_editor.state(), next);
    f.addButton(label, label, [this, next] { m_editor.rail().setRailState(m_editor.state(), next); }, selected);
}
void RailWorkbench::tools(GUIWindow& f)
{
    RailEditorState state;
    state.domain = RailEditDomain::Track;
    state.trackAction = RailTrackAction::AddTrack;
    auto choose = [this, &f](int icon, const char* name, RailEditorState next)
    {
        const bool selected = m_editor.rail().isRailStateSelected(m_editor.state(), next);
        BuilderToolbar::tool(f, icon, name, u8"单击选择，再次单击收起", [this, next, selected]
        {
            m_editor.beginTool();
            if (!selected)
                m_editor.rail().setRailState(m_editor.state(), next);
        }, selected);
    };
    choose(28, u8"铺轨", state);
    state = {};
    state.domain = RailEditDomain::Point;
    state.pointAction = RailPointAction::AddRoutePoint;
    choose(30, u8"路点", state);
    BuilderToolbar::tool(f, 31, u8"线路", u8"管理线路与控制点", [this]
    {
        stopFollowing();
        m_editor.beginTool();
        m_linesOpen = true;
    });
    BuilderToolbar::tool(f, 4, u8"列车", u8"编组与分配线路", [this]
    {
        m_editor.beginTool();
        m_trainsOpen = true;
    });
    BuilderToolbar::tool(f, 5, u8"检查", u8"查看铁路对象", [this]
    {
        m_editor.beginTool();
        m_inspect.open();
    });
}
void RailWorkbench::lines(GUIWindow& f)
{
    auto* rail = GameWorld::shared()->railSystem();
    if (!rail)
        return;
    auto& manager = rail->lineManager();
    const bool editing = m_editor.state().rail.isLineControlEditState();
    f.addButton("create", u8"创建线路", [this]
    {
        if (m_editor.state().rail.isLineControlEditState())
            m_editor.clearTool();
        m_editor.rail().createLine();
    });
    f.addButton("delete", u8"删除所选线路", [this] { m_editor.rail().deleteSelectedLine(); })
        .setEnable(manager.line(manager.selectedLineId()) && !m_editor.state().rail.isLineControlEditState());
    f.addButton("cancel", u8"取消预览", [this] { m_editor.rail().cancelLinePreview(m_editor.state()); });
    std::vector<GUIChoice> lines;
    for (const auto& line : manager.lines())
    {
        auto id = line.id;
        auto label = line.name + (line.isUsable ? "  " + std::to_string(int(line.totalLength)) + " m" : u8"  不可用");
        label += u8"  ·  " + std::to_string(line.controlPoints.size()) + u8" 点";
        GUIChoice choice{std::to_string(id), label, [this, id, rail]
        {
            if (m_editor.state().rail.isLineControlEditState() && id != rail->lineManager().selectedLineId())
                m_editor.clearTool();
            m_editor.rail().selectLine(id);
        }};
        choice.textColor = railLineColor(id);
        lines.push_back(std::move(choice));
    }
    f.addList("lines", std::move(lines), std::to_string(manager.selectedLineId()));
    auto* selected = manager.line(manager.selectedLineId());
    if (!selected)
    {
        f.addNote(manager.lines().empty() ? u8"先创建线路，再按顺序添加车站" : u8"选择线路预览停靠顺序");
        f.addNote(u8"悬停图标查看名称");
        return;
    }
    if (!selected->isUsable)
        f.addNote(selected->invalidReason);
    f.addButton("edit", editing ? u8"完成编辑" : u8"编辑 " + selected->name, [this, editing]
    {
        m_editor.beginTool();
        if (!editing)
            m_editor.rail().setRailState(m_editor.state(), lineTool(RailLineAction::AddControlPoint));
    }, editing);
    for (int i = 0; i < int(selected->controlPoints.size()); ++i)
    {
        const auto& p = selected->controlPoints[i];
        f.addNote(std::to_string(i + 1) + ". " + controlName(*rail, p) +
                  (p.isResolved ? "  " + std::to_string(int(p.distanceOnLine)) + "m" : ""));
        if (p.isInvalidStation())
        {
            std::vector<GUIChoice> replacements;
            for (const auto& candidate : rail->stationManager().stations())
                replacements.push_back({std::to_string(candidate.id), candidate.name,
                    [rail, line = selected->id, i, id = candidate.id] { rail->replaceMissingStation(line, i, id); }});
            if (!replacements.empty())
                f.addDropDown("replace" + std::to_string(i), u8"替换站点", std::move(replacements), "", u8"选择车站");
            f.addButton("removeMissing" + std::to_string(i), u8"移除该停靠", [this, i]
                { m_editor.rail().removeControlPointFromSelectedLine(i); });
            continue;
        }
        const auto* station = rail->stationManager().station(p.stationId);
        if (!station || !station->groupId)
            continue;
        auto choose = [rail,line=selected->id,i](int id) { rail->choosePlatform(line,i,id); };
        const auto* resolved = rail->stationManager().platform(p.resolvedPlatform);
        std::string label = resolved ? resolved->name : u8"未接通";
        std::vector<GUIChoice> tracks{{"-1",u8"自动选择",[choose]{ choose(-1); }}};
        for (int id : station->platforms)
            if (const auto* track = rail->stationManager().platform(id))
            {
                const auto name = track->name + (track->spans.empty() ? u8" · 未接通" : "");
                tracks.push_back({std::to_string(id),name,[choose,id]{ choose(id); }});
                if (id == p.requestedPlatform)
                    label = name;
            }
        if (p.requestedPlatform == InvalidRailPlatformId)
            label = u8"自动 · " + label;
        f.addDropDown("platform"+std::to_string(i),u8"停靠股道",std::move(tracks),
                      std::to_string(p.requestedPlatform),label);
    }
    if (!editing || m_editor.state().rail.lineAction == RailLineAction::RemoveControlPoint)
        return;
    std::vector<GUIChoice> targets;
    const auto* last = selected->controlPoints.empty() ? nullptr : &selected->controlPoints.back();
    for (const auto& station : rail->stationManager().stations())
        if (!last || last->kind != RailLineControlPointKind::Station || last->stationId != station.id)
            targets.push_back({"station" + std::to_string(station.id), station.name,
                           [this, id = station.id] { m_editor.rail().addStationToSelectedLine(id); }});
    for (const auto& point : rail->routePointManager().routePoints())
        if (!last || last->kind != RailLineControlPointKind::RoutePoint || last->routePointId != point.id)
            targets.push_back({"point" + std::to_string(point.id), point.name,
                           [this, id = point.id] { m_editor.rail().addRoutePointToSelectedLine(id); }});
    if (!targets.empty())
    {
        f.addNote(u8"可追加");
        f.addList("targets", std::move(targets), std::string{});
    }
}
void RailWorkbench::parameters(GUIWindow& f)
{
    auto& state = m_editor.state().rail;
    if (!state.isLineControlEditState())
    {
        if (state.isTrackEditState())
            f.addNote(u8"左键定起点和终点");
        else
            f.addNote(state.pointAction == RailPointAction::AddStation ? u8"点击轨道创建站点"
                                                                       : u8"点选轨道");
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
    f.setTitle(line->name);
    f.flow(106);
    tool(f, u8"追加", lineTool(RailLineAction::AddControlPoint));
    tool(f, u8"移除", lineTool(RailLineAction::RemoveControlPoint));
    f.stack();
    if (state.lineAction == RailLineAction::AddControlPoint)
    {
        f.addNote(u8"悬停查看名称，点加号追加");
        return;
    }
    f.addNote(u8"点减号或下方条目移除");

    std::vector<GUIChoice> points;
    for (size_t i = 0; i < line->controlPoints.size(); ++i)
    {
        const auto& p = line->controlPoints[i];
        std::string key = std::to_string(line->id) + "/" + std::to_string(i) + "/" + std::to_string(p.stationId) +
                          "/" + std::to_string(p.routePointId);
        points.push_back({key, std::to_string(i + 1) + ". " + controlName(*rail, p),
                          [this, i] { m_editor.rail().removeControlPointFromSelectedLine(static_cast<int>(i)); }});
    }
    f.addList("removePoints", std::move(points), std::string{});
}
void RailWorkbench::refreshRunningTrains()
{
    // Updating the countdown must not rebuild an open route picker.
    if (!m_trainsOpen)
        return;
    auto* rail = GameWorld::shared()->railSystem();
    if (!rail)
        return;
    for (auto [id, label] : m_trainStatus)
    {
        const auto* train = rail->trainManager().train(id);
        if (!train)
            continue;
        if (train->isManuallyStopped)
            label->setString(u8"手动停车");
        else if (train->isDwelling)
            label->setString(u8"到站停靠 " + std::to_string(int(std::ceil(train->dwellRemainingSeconds))) + "s");
        else
            label->setString(train->active ? u8"运行中" : u8"等待运行");
    }
}

void RailWorkbench::trains(GUIWindow& f)
{
    m_trainStatus.clear();
    auto* rail = GameWorld::shared()->railSystem();
    if (!rail)
        return;
    f.addButton("new", m_creating ? u8"取消创建" : u8"创建列车", [this] { m_creating = !m_creating; });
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
        f.addButton("buildVehicle", u8"自建载具 · 暂未开放", {}).setEnable(false);
    }
    if (rail->trainManager().trains().empty() && !m_creating)
        f.addNote(u8"创建列车后分配线路，即可自动运行");
    for (const auto& train : rail->trainManager().trains())
    {
        auto id = train.id;
        std::string key = std::to_string(id);
        f.addNote(train.name + u8"   车厢 " + std::to_string(train.carriageCount));
        const auto* line = rail->lineManager().line(train.lineId);
        if (train.pose.valid || (line && line->isUsable && line->totalLength > train.carriageCount * RailChassis::Pitch))
        {
            f.flow(98);
            f.addButton("follow"+key,u8"跟随",[this,id]{ follow(id,false); },m_follow==id && !m_cab);
            f.addButton("cab"+key,u8"驾驶室",[this,id]{ follow(id,true); },m_follow==id && m_cab);
            f.stack();
            if (m_follow==id)
                f.addButton("restore"+key,u8"返回建造视角 [Esc]",[this]{stopFollowing();});
        }
        f.flow(106);
        f.addButton("attach"+key,u8"连挂一节",[rail,id]
        {
            if (auto* item = rail->trainManager().train(id); item && item->carriageCount < 12)
                ++item->carriageCount;
        }).setEnable(train.carriageCount < 12);
        f.addButton("detach"+key,u8"摘下一节",[rail,id]
        {
            if (auto* item = rail->trainManager().train(id); item && item->carriageCount > 0)
                --item->carriageCount;
        }).setEnable(train.carriageCount > 0);
        f.stack();
        f.addSlider("speed"+key,u8"速度 (m/s)",train.speed,.25f,20.f,[rail,id](float value)
        {
            if (auto* t = rail->trainManager().train(id))
                t->speed = value;
        });
        f.addButton("run" + key, train.isManuallyStopped ? u8"恢复运行" : u8"停车",
                    [this, id] { m_editor.rail().toggleTrainRunning(id); });
        f.addButton("inspect" + key, u8"查看列车",
                    [this, rail, id] { m_editor.beginTool(); m_inspect.inspect(RailInspectTarget::train(id), rail); });
        f.addButton("delete" + key, u8"删除列车", [this, id] { m_editor.rail().deleteTrain(id); });
        m_trainStatus.emplace_back(id, &f.addLabel("running" + key, {}));
        if (!line)
            f.addNote(train.pose.valid ? u8"未分配线路，停在当前位置" : u8"未分配线路，暂未放置");
        else if (!line->isUsable)
            f.addNote(u8"等待接通 · " + line->invalidReason);
        else if (line->totalLength <= train.carriageCount * RailChassis::Pitch)
            f.addNote(u8"线路放不下当前编组，可摘下车厢或延长线路");
        std::vector<GUIChoice> routes;
        for (const auto& choice : rail->lineManager().lines())
            routes.push_back({std::to_string(choice.id), choice.name + (choice.isUsable ? "" : u8" · 等待接通"), [this, id, lineId = choice.id]
                                  { m_editor.rail().assignTrainLine(id, lineId); }});
        f.addDropDown("assign" + key, u8"分配线路", std::move(routes), std::to_string(train.lineId),
                      line ? line->name : u8"未分配");
    }
    refreshRunningTrains();
}
}
