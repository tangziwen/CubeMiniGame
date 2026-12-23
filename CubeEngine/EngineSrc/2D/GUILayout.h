#pragma once

#include "Math/vec2.h"
#include <vector>

namespace tzw
{
enum class GUIDock
{
    Center,
    Top,
    TopLeft,
    TopRight,
    Left,
    Right,
    BottomLeft,
    BottomRight
};

struct GUILayoutRect
{
    vec2 origin, size;
};
struct GUIAnchor
{
    vec2 position, pivot, offset;
    vec2 origin(vec2 size, vec2 viewport) const;
};
struct GUIToolbarLayout
{
    vec2 size;
    std::vector<GUILayoutRect> buttons;
};
GUIToolbarLayout layoutToolbar(int count, vec2 buttonSize, float availableWidth);
GUIToolbarLayout layoutTabbedToolbar(int tabs, int items, vec2 itemSize, float availableWidth);
struct GUIFlowCell
{
    int row;
    float x, width;
};

// Width zero occupies a whole row. Adjacent equal minimum widths form a wrapping grid.
struct GUIFlowLayout
{
    void arrange(float innerWidth, float gap, const std::vector<float>& minimumWidths);
    int hit(float x, int row) const;
    std::vector<GUIFlowCell> cells;
    int rows = 0;
};

struct GUIPopupLayout
{
    GUILayoutRect bounds;
    int rows;
};
GUIPopupLayout placeDropDown(GUILayoutRect anchor, vec2 viewport, int itemCount);

struct GUISplitLayout
{
    GUILayoutRect main, detail;
    bool stacked;
};

// Reserve a side inspector when the main view fits, otherwise put it below the main view.
GUISplitLayout splitForInspector(vec2 viewport, float minimumMainWidth, vec2 preferredDetail, float gap);
int guiColumns(float width, float cellWidth, float gap);
vec2 dockWindow(GUIDock dock, vec2 size, vec2 viewport, float gap, const std::vector<GUILayoutRect>& occupied);
}
