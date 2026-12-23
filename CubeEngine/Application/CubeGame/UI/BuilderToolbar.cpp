#include "BuilderToolbar.h"
#include "EditorPanel.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/Rail/RailSystem.h"
#include <algorithm>
#include <cmath>
#include "Texture/TextureMgr.h"

namespace tzw
{
namespace BuilderToolbar
{
void groupBadge(Button& button, bool show)
{
    if (auto* badge = button.getChildByName("groupBadge"))
    {
        badge->setIsVisible(show);
        return;
    }
    if (!show)
        return;
    auto* badge = GUIFrame::create(vec4(.06f,.15f,.22f,1), vec2(16,16));
    badge->setName("groupBadge");
    badge->setCornerRadius(4);
    badge->setLocalPriority(4);
    badge->setPos2D(46,35);
    for (vec2 pos : {vec2(3,3), vec2(9,3), vec2(6,9)})
    {
        auto* block = GUIFrame::create(vec4(.5f,.9f,1,1), vec2(4,4));
        block->setPos2D(pos);
        badge->addChild(block);
    }
    button.addChild(badge);
}

Button& tool(GUIWindow& bar, int icon, const std::string& name, const std::string& tip,
             std::function<void()> click, bool selected)
{
    static Texture* atlas = TextureMgr::shared()->getByPath("Blocks/BuilderIcons.png");
    const float x = (icon % 8) / 8.f, y = (4 - icon / 8) / 5.f;
    return bar.addTool(name, name, click, selected, atlas, {x,y}, {x + .125f,y + .2f}, tip);
}
}

void EditorPanel::sceneryFields(GUIWindow& f)
{
    auto& state = m_editorController.state();
    using Brush = SceneryEditingController::Brush;
    auto& edit = m_editorController.scenery();
    auto* system = GameWorld::shared()->scenery();
    if (!system)
    {
        f.addNote(u8"景物配置未能加载，请查看日志");
        return;
    }
    auto start = [this, &state](EditorMode mode)
    {
        m_editorController.clearTool();
        state.setMode(mode);
        m_parameters->resetScroll();
    };
    const auto* group = system->find(state.groupId());
    if (!state.canInspect())
        f.addButton("stop", state.isPlacing() || state.isMoving() || state.isCopying() ?
                    u8"返回选择 [右键 / Esc]" : u8"返回选择 [Esc]", [this] { m_editorController.clearTool(); });
    if (state.mode() == EditorMode::AssignToGroup)
    {
        if (const auto* source = system->find(edit.selected))
            f.addNote(u8"物件 · " + source->name);
        f.addNote(u8"点选目标组 · 保持原位");
        return;
    }
    if (state.canInspect())
    {
        const auto* selected = system->find(edit.selected);
        if (selected)
        {
            const int id = selected->id;
            const bool movable = system->canMove(id);
            if (!selected->isGroup())
            {
                f.addNote(group ? u8"所属组 · " + group->name : u8"所属 · 世界");
                f.addTextInput("name", u8"名称", selected->name, [system,id](const std::string& value)
                    { system->rename(id, value); });
                const auto* def = system->findDefinition(selected->definition);
                if (def && (!group || group->station || !def->trackKit))
                    f.addButton("sample", u8"摆放同款", [this, system, id]
                    {
                        if (m_editorController.sampleScenery(*system, id))
                            m_parameters->resetScroll();
                    });
            }
            else
            {
                f.addButton("enter", u8"编辑部件", [this, &edit, system, id]
                {
                    closeTools();
                    edit.enter(m_editorController.state(), *system, id);
                });
                auto* rail = system->rail();
                if (selected->station && rail)
                {
                    if (!movable)
                        f.addNote(u8"站轨外接或共用，无法移动");
                    if (const auto* station = rail->stationManager().forGroup(id))
                    {
                        if (station->platforms.empty())
                            f.addNote(u8"无股道 · 可沿月台铺轨");
                        for (int trackId : station->platforms)
                        {
                            const auto* track = rail->stationManager().platform(trackId);
                            if (!track)
                                continue;
                            const std::string key = std::to_string(trackId);
                            char length[64];
                            std::snprintf(length,sizeof(length),u8"%.2f m",track->length());
                            f.addTextInput("track"+key,track->spans.empty() ? u8"未接通" : length,track->name,
                                [rail,trackId](const std::string& name)
                                {
                                    if (auto* item = rail->stationManager().platform(trackId); item && !name.empty())
                                        item->name = name;
                                });
                            if (!track->spans.empty())
                                f.addSlider("stop"+key,u8"停车位置 (%)",track->stopRatio*100,0,100,[rail,trackId](float v)
                                {
                                    if (auto* item = rail->stationManager().platform(trackId))
                                    {
                                        item->stopRatio = v * .01f;
                                        rail->syncStations(true);
                                    }
                                },0);
                        }
                    }
                }
                f.stack();
            }
            if (movable)
            {
                f.flow(106);
                f.addButton("move", selected->isGroup() ? u8"整组移动" : u8"移动", [start, group]
                    { start(group ? EditorMode::GroupMovePart : EditorMode::MoveObject); });
            }
            f.addButton("copy", selected->station ? u8"整站复制 [C]" : selected->isGroup() ? u8"整组复制 [C]" : u8"复制 [C]", [start, group] { start(group ? EditorMode::GroupDuplicatePart : EditorMode::DuplicateObject); });
            f.stack();
            if (movable)
            {
                f.addNote(u8"拖轴移动 · 拖环旋转");
                f.flow(106);
                f.addButton("rotate", u8"转 90°", [system, id]
                {
                    SceneryPose next = system->find(id)->local;
                    next.yaw = std::remainder(next.yaw + 90, 360.f);
                    system->setPose(id, next);
                });
            }
            const bool last = group && system->childCount(group->id) == 1;
            if (last)
            {
                f.stack();
                f.addNote(group->station ? u8"移除最后一件将拆站留轨" : u8"移除最后一件将解散建筑");
            }
            f.addButton("remove", selected->station ? u8"拆站留轨" : selected->isGroup() || last ? u8"删除整组" : u8"删除单件",
                        [system, &edit, &state] { edit.deleteSelection(state, *system); });
            f.stack();
        }
        else if (m_showGroups)
        {
            std::vector<GUIChoice> groups;
            for (const auto& [id, node] : system->nodes())
                if (node.isGroup())
                    groups.push_back({std::to_string(id), node.name + "  #" + std::to_string(id),
                                      [this, &edit, groupId = id]
                                      {
                                          m_showGroups = false;
                                          edit.selected = groupId;
                                      }});
            if (!groups.empty())
                f.addList("groups", std::move(groups));
            else
                f.addNote(u8"在空地放置建筑基座即可建组");
            f.addButton("close", u8"关闭列表", [this] { m_showGroups = false; });
            return;
        }
        if (selected && selected->isGroup())
        {
            f.addButton("samplePart", u8"吸取部件", [start, &edit]
            {
                edit.selected = 0;
                start(EditorMode::SampleObject);
            });
            f.addButton("saveBlueprint", u8"蓝图（暂未开放）", {}).setEnable(false);
        }
        if (!selected)
            return;
        const int id = selected->id;
        const bool advanced = m_advancedSelection == id;
        f.addButton("advanced", advanced ? u8"收起进阶操作" : u8"进阶操作", [this, id, advanced]
        {
            m_advancedSelection = advanced ? 0 : id;
            m_removeStation = 0;
        }, advanced);
        if (!advanced)
            return;
        if (!group && !selected->isGroup())
        {
            f.addButton("createGroup", u8"以此件建组并进入", [this, system, &edit, id = selected->id]
            {
                const int groupId = system->createGroup(id);
                if (groupId)
                {
                    closeTools();
                    edit.enter(m_editorController.state(), *system, groupId);
                }
            });
            f.addButton("join", u8"加入已有组", [start] { start(EditorMode::AssignToGroup); })
                .setEnable(std::any_of(system->nodes().begin(), system->nodes().end(),
                    [](const auto& entry) { return entry.second.isGroup(); }));
        }
        if (group)
            f.addButton("detach", u8"移出组，保留位置", [system, &edit, &state, id]
                { edit.removeMember(state, *system, id, true); });
        if (selected->isGroup() || group)
            f.addButton("pivot", u8"设置建筑原点", [this, system, &edit, &state, id]
            {
                closeTools();
                if (state.inGroup() || edit.enter(state, *system, id))
                    state.setMode(EditorMode::GroupSetPivot);
            });
        if (selected->isGroup())
        {
            if (!selected->station)
                f.addButton("convertStation", u8"设为车站", [system,id]{ system->makeStation(id); });
            else if (auto* rail = system->rail(); rail && system->canMove(id))
            {
                const auto* station = rail->stationManager().forGroup(id);
                if (station && !station->platforms.empty())
                {
                    if (m_removeStation != id)
                        f.addButton("previewTracks",u8"预览连轨拆站",[this,id]{ m_removeStation = id; });
                    else
                    {
                        for (int key : station->platforms)
                            if (const auto* track = rail->stationManager().platform(key))
                                for (const auto& span : track->spans)
                                    f.addNote(u8"轨道 #" + std::to_string(span.segmentId) + rail->trackImpact(span.segmentId));
                        f.addButton("cancelTracks",u8"取消连轨拆除",[this]{ m_removeStation = 0; });
                        f.addButton("removeTracks",u8"确认拆站和上述轨道",[this,rail,&edit,id]
                        {
                            if (rail->removeStationTracks(id))
                                edit.selected = 0;
                            m_removeStation = 0;
                        });
                    }
                }
            }
            f.addButton("ungroup", selected->station ? u8"解组并保留铁路" : u8"解组", [&edit, system, id]
                { system->ungroup(id); edit.selected = 0; });
        }
        if (system->canMove(id))
        {
            const char* axes[] = {"X", "Y", "Z"};
            for (int axis = 0; axis < 3; ++axis)
            {
                vec3 p = selected->local.position;
                f.addNumber(axes[axis], axes[axis], p[axis], [system, id, axis](float x)
                {
                    SceneryPose next = system->find(id)->local;
                    next.position[axis] = x;
                    system->setPose(id, next);
                });
            }
            f.addNumber("angle", u8"朝向 (°)", selected->local.yaw, [system, id](float v)
            {
                SceneryPose next = system->find(id)->local;
                next.yaw = v;
                system->setPose(id, next);
            });
        }
        return;
    }
    if (state.isSampling())
        return;
    if (state.mode() == EditorMode::GroupSetPivot)
        f.addNote(u8"组内部件保持原位");
    f.flow(105);
    f.addButton("auto", u8"自动吸附", [&edit] { edit.free = false; }, !edit.free);
    f.addButton("free", u8"自由放置", [&edit] { edit.free = true; edit.hasStart = false; }, edit.free);
    f.stack();
    std::vector<GUIChoice> spacings;
    for (float v : {.125f,.25f,.5f,1.f,2.f})
    {
        char label[24];
        std::snprintf(label, sizeof(label), "%g m", v);
        spacings.push_back({std::to_string(v), label, [&edit,v] { edit.step = v; edit.hasStart = false; }});
    }
    f.addDropDown("step", u8"网格", spacings, std::to_string(edit.step));
    f.addCheckBox("level", group ? u8"固定组内高度" : u8"固定世界高度", edit.fixedLevel,
                  [&edit](bool fixed) { edit.fixedLevel = fixed; edit.hasStart = false; });
    f.addNumber("height", edit.fixedLevel ? u8"高度 (m)" : u8"离地 (m)", edit.height,
                [&edit](float value) { edit.height = value; });
    if (state.isTransforming())
        return;
    f.addNumber("yaw", u8"朝向 (°)", edit.yaw, [&edit](float value) { edit.yaw = value; });
    f.addButton("turn", u8"旋转 90° [T]", [&edit] { edit.yaw = std::remainder(edit.yaw + 90, 360.f); });
    if (!state.isPlacing())
        return;
    const auto* definition = system->findDefinition(edit.definition);
    if (!definition)
        return;
    if (definition->isTemplate())
        f.addNote(u8"放下即成组 · 双击可编辑部件");
    else if (!group)
    {
        f.flow(105);
        f.addButton("independent", u8"独立摆放", [this] { setSmartGrouping(false); }, !edit.smartGrouping);
        f.addButton("smart", u8"智能归组", [this] { setSmartGrouping(true); }, edit.smartGrouping);
        f.stack();
        if (definition->stationPart() && definition->groupStarter)
            f.addNote(edit.smartGrouping ? u8"靠近月台加入，空地建站" :
                (definition->trackKit ? u8"独立新建车站" : u8"作为散件摆放"));
        else if (edit.smartGrouping && definition->groupStarter)
            f.addNote(u8"紧邻加入，空地建组");
    }
    if (!edit.free && !definition->prop && !definition->isTemplate() &&
        (group || !definition->groupStarter || !edit.smartGrouping))
    {
        f.flow(74);
        auto brush = [&f,&edit](const char* label, Brush mode)
        {
            f.addButton(label, label, [&edit,mode] { edit.hasStart = false; edit.brush = mode; }, edit.brush == mode);
        };
        brush(u8"单件", Brush::Single);
        brush(u8"成排", Brush::Row);
        brush(u8"铺满", Brush::Rectangle);
        f.stack();
    }
    std::vector<GUIChoice> materials, tints;
    const char* names[] = {u8"素色",u8"木纹",u8"混凝土",u8"红砖"};
    const char* colors[] = {u8"原色",u8"陶红",u8"湖蓝",u8"松绿",u8"麦黄",u8"石墨"};
    for (int i = 0; i < ScenerySystem::MaterialCount; ++i)
        materials.push_back({std::to_string(i), names[i], [&edit,i] { edit.material = i; }});
    for (int i = 0; i < ScenerySystem::TintCount; ++i)
        tints.push_back({std::to_string(i), colors[i], [&edit,i] { edit.tint = i; }});
    f.addDropDown("material", u8"材质", materials, std::to_string(edit.material));
    f.addDropDown("tint", u8"染色", tints, std::to_string(edit.tint));
    if (!edit.free && edit.brush != Brush::Single)
        f.addNote(u8"沿用起点高度");
    else if (!edit.free && !definition->sockets.empty())
        f.addNote(u8"青色可接 · 金色已吸附");
    else
        f.addNote(definition->name);
    f.addNote(u8"Shift 自由放置 · PgUp/PgDn 调高低");
}
}
