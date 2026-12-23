#include "BuilderFeedback.h"
#include "CubeGame/Editor/BuilderPicking.h"
#include "CubeGame/Editor/EditorController.h"
#include "Engine/Engine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

namespace tzw
{
namespace
{
using Icon = BuilderFeedback::Icon;
constexpr int Size = 42;
constexpr int Samples = 3;
constexpr int Width = Size * Samples;
struct Point { float x, y; };
struct Color { unsigned char r, g, b, a = 255; };
constexpr Color Ink{23, 37, 50}, White{255, 255, 255}, Gold{255, 211, 82};

// A 20-unit glyph sits beside the pointer. Rasterize only when the active tool changes.
struct Badge
{
    std::array<Color, Width * Width> pixels;

    Badge() { pixels.fill({0, 0, 0, 0}); }

    void dot(Point p, float radius, Color color = White)
    {
        const float x = (p.x + 15) * Samples - .5f, y = (p.y + 15) * Samples - .5f;
        const float r = radius * Samples;
        for (int j = std::max(0, int(y - r)); j <= std::min(Width - 1, int(y + r)); ++j)
            for (int i = std::max(0, int(x - r)); i <= std::min(Width - 1, int(x + r)); ++i)
                if ((i - x) * (i - x) + (j - y) * (j - y) <= r * r)
                    pixels[j * Width + i] = color;
    }

    void stroke(std::initializer_list<Point> path, Color color = White, float thickness = 2)
    {
        Point a = *path.begin();
        for (auto it = path.begin() + 1; it != path.end(); ++it)
        {
            const float dx = it->x - a.x, dy = it->y - a.y;
            const int n = 1 + int(Samples * std::max(std::abs(dx), std::abs(dy)));
            for (int i = 0; i <= n; ++i)
                dot({a.x + dx * i / n, a.y + dy * i / n}, thickness * .5f, color);
            a = *it;
        }
    }

    std::array<unsigned char, Size * Size * 4> rgba() const
    {
        std::array<unsigned char, Size * Size * 4> result{};
        for (int y = 0; y < Size; ++y)
            for (int x = 0; x < Size; ++x)
            {
                int r = 0, g = 0, b = 0, count = 0;
                for (int j = 0; j < Samples; ++j)
                    for (int i = 0; i < Samples; ++i)
                    {
                        const auto& p = pixels[(y * Samples + j) * Width + x * Samples + i];
                        if (p.a) { r += p.r; g += p.g; b += p.b; ++count; }
                    }
                if (!count)
                    continue;
                auto* out = &result[(y * Size + x) * 4];
                out[0] = static_cast<unsigned char>(r / count);
                out[1] = static_cast<unsigned char>(g / count);
                out[2] = static_cast<unsigned char>(b / count);
                out[3] = static_cast<unsigned char>(255 * count / (Samples * Samples));
            }
        return result;
    }

    void draw(Icon icon)
    {
        const bool remove = icon == Icon::Bulldozer || icon == Icon::RemovePart ||
                            icon == Icon::RemoveStop || icon == Icon::ErasePlants || icon == Icon::BlockedTrack;
        const Color bg = remove ? Color{158, 53, 36} : Ink;
        dot({10,10}, 16, Ink);
        dot({10,10}, 15, White);
        dot({10,10}, 13.5f, bg);

        auto sign = [&](float x, float y, bool plus)
        {
            stroke({{x-3,y},{x+3,y}}, Gold, 2.5f);
            if (plus)
                stroke({{x,y-3},{x,y+3}}, Gold, 2.5f);
        };
        switch (icon)
        {
        case Icon::Bulldozer:
            stroke({{4,15},{12,15}}, White, 5);
            stroke({{4,15},{12,15}}, bg, 1.5f);
            stroke({{3,10},{4,4},{9,4},{11,9},{14,9},{14,10},{3,10}}, Gold, 2.5f);
            stroke({{17,8},{17,15},{19,16}}, White, 2.5f);
            break;
        case Icon::RemovePart:
            stroke({{3,6},{10,2},{17,6},{17,14},{10,18},{3,14},{3,6},{10,10},{17,6}});
            stroke({{10,10},{10,18}});
            break;
        case Icon::Track:
        case Icon::IncludeTrack:
        case Icon::BlockedTrack:
            for (float y : {5.f, 10.f, 15.f})
            {
                const float x = 14 - .4f * y;
                stroke({{x-7,y},{x+7,y}}, Gold);
            }
            stroke({{10,2},{3,18}});
            stroke({{17,2},{10,18}});
            if (icon == Icon::IncludeTrack)
            {
                dot({17,14}, 5, bg);
                sign(17,14,true);
            }
            else if (icon == Icon::BlockedTrack)
            {
                stroke({{3,3},{17,17}}, bg, 6);
                stroke({{3,3},{17,17}}, White, 3);
            }
            break;
        case Icon::RoutePoint:
            stroke({{5,18},{5,2},{17,5},{5,10}}, Gold, 2.5f);
            break;
        case Icon::AddStop:
        case Icon::RemoveStop:
            stroke({{3,16},{10,16},{10,5},{16,5}});
            dot({3,16}, 2.5f);
            dot({16,5}, 2.5f);
            sign(4,6,icon == Icon::AddStop);
            break;
        case Icon::Raise:
        case Icon::Lower:
            stroke({{1,17},{5,14},{10,13},{15,14},{19,17}});
            stroke({{10,2},{10,10}}, Gold, 2.5f);
            if (icon == Icon::Raise)
                stroke({{5,6},{10,1},{15,6}}, Gold, 2.5f);
            else
                stroke({{5,6},{10,11},{15,6}}, Gold, 2.5f);
            break;
        case Icon::Flatten:
            stroke({{1,16},{5,11},{15,11},{19,16}});
            stroke({{4,6},{16,6}}, Gold, 3);
            break;
        case Icon::Smooth:
            stroke({{1,14},{5,12},{9,13},{14,15},{19,13}});
            stroke({{3,8},{8,5},{13,6},{17,8}}, Gold, 3);
            break;
        case Icon::DigSphere:
        case Icon::FillSphere:
            dot({10,10}, 9);
            dot({10,10}, 7, bg);
            sign(10,10,icon == Icon::FillSphere);
            break;
        case Icon::DigBox:
        case Icon::FillBox:
            stroke({{3,3},{17,3},{17,17},{3,17},{3,3}});
            sign(10,10,icon == Icon::FillBox);
            break;
        case Icon::Paint:
            stroke({{17,3},{10,10}}, Gold, 4);
            stroke({{7,12},{4,16},{8,15}}, White, 4);
            break;
        case Icon::Slope:
            stroke({{2,16},{18,4}}, Gold, 3);
            stroke({{10,16},{18,16},{18,10}});
            break;
        case Icon::Water:
        case Icon::Drain:
            for (float y : {11.f, 16.f})
                stroke({{1,y},{5,y-2},{10,y},{15,y-2},{19,y}}, {106,210,255});
            sign(10,4,icon == Icon::Water);
            break;
        case Icon::Plant:
        case Icon::Path:
        case Icon::ErasePlants:
            stroke({{10,14},{10,9},{5,4},{3,4},{4,7},{10,9},{15,3},{18,3},{16,7},{10,9}}, {142,238,155});
            if (icon == Icon::Path)
                for (float x : {4.f, 10.f, 16.f})
                    dot({x,17}, 1.6f);
            else if (icon == Icon::ErasePlants)
                stroke({{3,17},{17,3}}, White, 3);
            else
                stroke({{5,17},{15,17}});
            break;
        case Icon::Sample:
            stroke({{3,17},{14,6}});
            stroke({{7,13},{16,4}}, Gold, 5);
            stroke({{8,4},{16,12}});
            break;
        case Icon::Assign:
            stroke({{8,4},{3,4},{3,16},{8,16}});
            stroke({{12,4},{17,4},{17,16},{12,16}});
            sign(10,10,true);
            break;
        case Icon::Pivot:
            dot({10,10}, 7);
            dot({10,10}, 5, bg);
            stroke({{1,10},{19,10}}, Gold);
            stroke({{10,1},{10,19}}, Gold);
            break;
        case Icon::Copy:
            stroke({{3,13},{3,3},{13,3}});
            stroke({{7,7},{17,7},{17,17},{7,17},{7,7}}, Gold);
            break;
        case Icon::Row:
        case Icon::Rectangle:
            for (float x : {3.f, 10.f, 17.f})
            {
                dot({x,10}, 2.4f, Gold);
                if (icon == Icon::Rectangle)
                {
                    dot({x,4}, 2);
                    dot({x,16}, 2);
                }
            }
            break;
        case Icon::Arrow: break;
        }

        // Preserve the tip as the only hotspot, including over a small target.
        stroke({{-9,-4},{-5,4}}, Ink, 5);
        stroke({{-13,-13},{-13,1},{-9,-4},{-2,-4},{-13,-13}}, Ink, 3);
        stroke({{-9,-4},{-5,4}}, White, 2.5f);
        for (float y = 0; y <= 14; y += .25f)
            stroke({{-13,y-13},{-13 + (y <= 9 ? y * 1.2f : (14-y)*.8f),y-13}}, White, 1);
    }
};
}

namespace
{
struct Style { const char* name; vec4 color; };
const Style& style(BuilderFeedback::Theme theme)
{
    using Theme = BuilderFeedback::Theme;
    static const Style styles[] = {
        {u8"检查", {.19f,.23f,.28f,1}}, {u8"地形", {.58f,.35f,.12f,1}},
        {u8"水面", {.06f,.37f,.66f,1}}, {u8"植被", {.11f,.43f,.25f,1}},
        {u8"建造", {.13f,.36f,.57f,1}}, {u8"铁路", {.64f,.32f,.05f,1}},
        {u8"车站", {.02f,.43f,.48f,1}}, {u8"线路", {.42f,.27f,.7f,1}},
        {u8"列车", {.24f,.33f,.65f,1}}, {u8"拆除", {.73f,.19f,.13f,1}}
    };
    static_assert(std::size(styles) == static_cast<size_t>(Theme::Removal) + 1);
    return styles[static_cast<size_t>(theme)];
}
}

vec4 BuilderFeedback::color(Theme theme) { return style(theme).color; }
const char* BuilderFeedback::category(Theme theme) { return style(theme).name; }

BuilderFeedback::Tool BuilderFeedback::choose(EditorController& editor)
{
    const auto& state = editor.state();
    if (state.isRemoving())
        return state.inGroup() ? Tool{Icon::RemovePart, Theme::Removal, u8"组内单件"}
                               : Tool{Icon::Bulldozer, Theme::Removal, u8"整组或散件"};
    if (state.isSampling()) return {Icon::Sample, Theme::Build, u8"吸取同款"};
    if (state.isCopying()) return {Icon::Copy, Theme::Build, u8"放置副本"};
    if (state.isMoving()) return {Icon::Arrow, Theme::Build, u8"移动到此处"};
    if (state.mode() == EditorMode::AssignToGroup) return {Icon::Assign, Theme::Build, u8"选择目标组"};
    if (state.mode() == EditorMode::GroupSetPivot) return {Icon::Pivot, Theme::Build, u8"设置组原点"};
    if (state.mode() == EditorMode::StationIncludeTrack)
        return {editor.rail().inclusionBlocked() ? Icon::BlockedTrack : Icon::IncludeTrack, Theme::Station, u8"纳入已有轨道"};
    if (state.mode() == EditorMode::StationLayTrack) return {Icon::Track, Theme::Station, u8"站内铺轨"};
    if (state.isRailActive())
    {
        const auto& rail = state.rail;
        if (rail.isTrackEditState())
            return rail.trackAction == RailTrackAction::AddTrack ? Tool{Icon::Track, Theme::Rail, u8"铺设轨道"}
                                                               : Tool{Icon::Bulldozer, Theme::Removal, u8"拆除轨道"};
        if (rail.isLineControlEditState())
            return rail.lineAction == RailLineAction::AddControlPoint ? Tool{Icon::AddStop, Theme::Line, u8"追加控制点"}
                                                                     : Tool{Icon::RemoveStop, Theme::Line, u8"移除控制点"};
        if (rail.isPointEditState())
        {
            if (rail.pointAction == RailPointAction::AddRoutePoint) return {Icon::RoutePoint, Theme::Rail, u8"放置路点"};
            if (rail.pointAction == RailPointAction::AddStation) return {Icon::AddStop, Theme::Station, u8"放置站点"};
            return {Icon::Bulldozer, Theme::Removal, rail.pointAction == RailPointAction::DeleteStation ?
                    u8"删除站点" : u8"删除路点"};
        }
    }
    if (state.isTerrainActive())
    {
        using Action = TerrainToolAction;
        switch (state.terrainAction)
        {
        case Action::RaiseSurface: return {Icon::Raise, Theme::Terrain, u8"升高"};
        case Action::LowerSurface: return {Icon::Lower, Theme::Terrain, u8"降低"};
        case Action::Flatten: return {Icon::Flatten, Theme::Terrain, u8"取高平整"};
        case Action::Smooth: return {Icon::Smooth, Theme::Terrain, u8"平滑"};
        case Action::CarveSphere: return {Icon::DigSphere, Theme::Terrain, u8"球形挖去"};
        case Action::RaiseSphere: return {Icon::FillSphere, Theme::Terrain, u8"球形填土"};
        case Action::CarveBox: return {Icon::DigBox, Theme::Terrain, u8"盒形挖去"};
        case Action::RaiseBox: return {Icon::FillBox, Theme::Terrain, u8"盒形填土"};
        case Action::PaintSurface: return {Icon::Paint, Theme::Terrain, u8"涂刷材质"};
        case Action::Slope: return {Icon::Slope, Theme::Terrain, u8"坡面"};
        case Action::Water: return {Icon::Water, Theme::Water, u8"添加水面"};
        case Action::RemoveWater: return {Icon::Drain, Theme::Water, u8"移除水面"};
        case Action::None: break;
        }
    }
    if (state.mode() == EditorMode::PlaceVegetation)
    {
        using Mode = VegetationEditingController::Mode;
        const auto& v = editor.vegetation();
        const bool trees = state.plantKind == PlantKind::Tree;
        switch (v.mode)
        {
        case Mode::Density: return {Icon::Plant, Theme::Vegetation, v.mixed ? u8"范围混种" : trees ? u8"范围植树" : u8"范围种草"};
        case Mode::Path: return {Icon::Path, Theme::Vegetation, v.mixed ? u8"沿线混种" : trees ? u8"沿线植树" : u8"沿线种草"};
        case Mode::Erase: return {Icon::ErasePlants, Theme::Removal, u8"擦除植被"};
        case Mode::Single: return {Icon::Arrow, Theme::Vegetation, trees ? u8"单株植树" : u8"单株种草"};
        }
    }
    if (state.isPlacing())
    {
        using Brush = SceneryEditingController::Brush;
        const auto& edit = editor.scenery();
        const auto theme = editor.category() == SceneryCategory::Station ? Theme::Station : Theme::Build;
        if (edit.free || edit.shift) return {Icon::Arrow, theme, u8"自由放置"};
        if (edit.brush == Brush::Row) return {Icon::Row, theme, edit.hasStart ? u8"成排 · 选终点" : u8"成排 · 选起点"};
        if (edit.brush == Brush::Rectangle) return {Icon::Rectangle, theme, edit.hasStart ? u8"铺满 · 选终点" : u8"铺满 · 选起点"};
        return {Icon::Arrow, theme, state.inGroup() ? u8"组内放置" : u8"放置物件"};
    }
    return {};
}

void BuilderFeedback::updateCursor(Icon next)
{
    auto* engine = Engine::shared();
    if (next != Icon::Arrow && !BuilderPicking::acceptsWorldPointer(engine->getMousePos()))
        next = Icon::Arrow;
    if (next == m_current)
        return;
    m_current = next;
    if (next == Icon::Arrow)
        engine->setCursorImage();
    else
    {
        Badge badge;
        badge.draw(next);
        auto pixels = badge.rgba();
        engine->setCursorImage(pixels.data(), Size, Size, 1, 1);
    }
}
}
