#include "GUILayout.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace tzw
{
vec2 GUIAnchor::origin(vec2 size, vec2 viewport) const
{
    return {std::clamp(viewport.x * position.x - size.x * pivot.x + offset.x, 0.f, std::max(0.f, viewport.x - size.x)),
            std::clamp(viewport.y * position.y - size.y * pivot.y + offset.y, 0.f, std::max(0.f, viewport.y - size.y))};
}

GUIToolbarLayout layoutToolbar(int count, vec2 buttonSize, float availableWidth)
{
    GUIToolbarLayout layout;
    if (count <= 0)
        return layout;
    constexpr float gap = 6;
    buttonSize.x = std::min(buttonSize.x, std::max(1.f, availableWidth));
    const int columns = std::min(count, guiColumns(availableWidth, buttonSize.x, gap));
    const int rows = (count + columns - 1) / columns;
    layout.size = {columns * (buttonSize.x + gap) - gap, rows * (buttonSize.y + gap) - gap};
    for (int i = 0; i < count; ++i)
    {
        const int row = i / columns;
        const int n = std::min(columns, count - row * columns);
        const float x = ((columns - n) * .5f + i % columns) * (buttonSize.x + gap);
        layout.buttons.push_back({{x, (rows - row - 1) * (buttonSize.y + gap)}, buttonSize});
    }
    return layout;
}

GUIToolbarLayout layoutTabbedToolbar(int tabs, int items, vec2 itemSize, float availableWidth)
{
    const float padding = std::clamp((availableWidth - 1.f) * .5f, 0.f, 9.f);
    const float inner = std::max(1.f, availableWidth - 2 * padding);
    auto header = layoutToolbar(tabs, {102, 32}, inner);
    auto grid = layoutToolbar(items, itemSize, inner);
    const float width = std::max(header.size.x, grid.size.x);
    const float gap = items && tabs ? 8.f : 0.f;
    GUIToolbarLayout panel;
    panel.size = {width + 2 * padding, header.size.y + gap + grid.size.y + 2 * padding};
    for (auto tab : header.buttons)
    {
        tab.origin += vec2(padding + (width - header.size.x) * .5f, padding + grid.size.y + gap);
        panel.buttons.push_back(tab);
    }
    for (auto item : grid.buttons)
    {
        item.origin += vec2(padding + (width - grid.size.x) * .5f, padding);
        panel.buttons.push_back(item);
    }
    return panel;
}

GUIPopupLayout placeDropDown(GUILayoutRect anchor, vec2 viewport, int itemCount)
{
    constexpr float rowHeight = 26;
    constexpr int maxRows = 8;
    if (viewport.x <= 0 || viewport.y <= 0 || itemCount <= 0)
        return {};
    const float below = std::max(0.f, anchor.origin.y);
    const float above = std::max(0.f, viewport.y - anchor.origin.y - anchor.size.y);
    const int desired = std::min(itemCount, maxRows);
    const bool down = below >= desired * rowHeight || below >= above;
    const int rows = std::min(desired, std::max(1, int((down ? below : above) / rowHeight)));
    const vec2 size(std::clamp(anchor.size.x, 0.f, viewport.x), std::min(viewport.y, rows * rowHeight));
    const vec2 origin(
        std::clamp(anchor.origin.x, 0.f, viewport.x - size.x),
        std::clamp(down ? anchor.origin.y - size.y : anchor.origin.y + anchor.size.y, 0.f, viewport.y - size.y));
    return {{origin, size}, rows};
}

GUISplitLayout splitForInspector(vec2 viewport, float minimumMainWidth, vec2 preferred, float gap)
{
    vec2 inner(std::max(0.f, viewport.x - 2 * gap), std::max(0.f, viewport.y - 2 * gap));
    float detailWidth = std::min(preferred.x, inner.x * .35f);
    float mainWidth = std::max(0.f, inner.x - detailWidth - gap);
    if (mainWidth >= minimumMainWidth)
        return {{{gap, gap}, {mainWidth, inner.y}},
                {{2 * gap + mainWidth, viewport.y - gap - std::min(preferred.y, inner.y)},
                 {detailWidth, std::min(preferred.y, inner.y)}},
                false};

    float detailHeight = std::min(preferred.y, inner.y * .36f);
    return {{{gap, 2 * gap + detailHeight}, {inner.x, std::max(0.f, inner.y - detailHeight - gap)}},
            {{gap, gap}, {inner.x, detailHeight}},
            true};
}

int guiColumns(float width, float cellWidth, float gap)
{
    return std::max(1, static_cast<int>((width + gap) / std::max(1.f, cellWidth + gap)));
}

void GUIFlowLayout::arrange(float width, float gap, const std::vector<float>& minimumWidths)
{
    cells.clear();
    rows = 0;
    width = std::max(0.f, width);
    size_t i = 0;
    while (i < minimumWidths.size())
    {
        float minimum = minimumWidths[i];
        if (minimum <= 0)
        {
            cells.push_back({rows++, 0, width});
            ++i;
            continue;
        }
        size_t end = i + 1;
        while (end < minimumWidths.size() && minimumWidths[end] == minimum)
            ++end;
        int columns = guiColumns(width, minimum, gap);
        float cellWidth = (width - (columns - 1) * gap) / columns;
        int column = 0;
        while (i < end)
        {
            cells.push_back({rows, column * (cellWidth + gap), cellWidth});
            ++i;
            if (++column == columns)
            {
                column = 0;
                ++rows;
            }
        }
        if (column)
            ++rows;
    }
}

int GUIFlowLayout::hit(float x, int row) const
{
    auto it = std::lower_bound(cells.begin(), cells.end(), row,
                               [](const GUIFlowCell& cell, int row) { return cell.row < row; });
    for (; it != cells.end() && it->row == row; ++it)
        if (x >= it->x && x < it->x + it->width)
            return static_cast<int>(it - cells.begin());
    return -1;
}

vec2 dockWindow(GUIDock dock, vec2 size, vec2 viewport, float gap, const std::vector<GUILayoutRect>& occupied)
{
    vec2 available(std::max(0.f, viewport.x - size.x), std::max(0.f, viewport.y - size.y));
    vec2 ideal = available * .5f;
    switch (dock)
    {
    case GUIDock::Top:
        ideal.y = available.y - gap;
        break;
    case GUIDock::TopLeft:
        ideal = {gap, available.y - gap};
        break;
    case GUIDock::TopRight:
        ideal = {available.x - gap, available.y - gap};
        break;
    case GUIDock::Left:
        ideal.x = gap;
        break;
    case GUIDock::Right:
        ideal.x = available.x - gap;
        break;
    case GUIDock::BottomLeft:
        ideal = {gap, gap};
        break;
    case GUIDock::BottomRight:
        ideal = {available.x - gap, gap};
        break;
    default:
        break;
    }
    std::vector<float> xs{ideal.x}, ys{ideal.y};
    for (const auto& r : occupied)
    {
        xs.push_back(r.origin.x - gap - size.x);
        xs.push_back(r.origin.x + r.size.x + gap);
        ys.push_back(r.origin.y - gap - size.y);
        ys.push_back(r.origin.y + r.size.y + gap);
    }
    vec2 best;
    float bestArea = std::numeric_limits<float>::max(), bestDistance = bestArea;
    for (float x : xs)
        for (float y : ys)
        {
            vec2 p(std::clamp(x, 0.f, available.x), std::clamp(y, 0.f, available.y));
            float area = 0;
            for (const auto& r : occupied)
            {
                float w = std::min(p.x + size.x, r.origin.x + r.size.x) - std::max(p.x, r.origin.x);
                float h = std::min(p.y + size.y, r.origin.y + r.size.y) - std::max(p.y, r.origin.y);
                area += std::max(0.f, w) * std::max(0.f, h);
            }
            vec2 delta = p - ideal;
            float distance = vec2::DotProduct(delta, delta);
            if (area < bestArea || (area == bestArea && distance < bestDistance))
            {
                best = p;
                bestArea = area;
                bestDistance = distance;
            }
        }
    return best;
}
}
