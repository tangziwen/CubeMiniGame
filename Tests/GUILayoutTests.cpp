#include "2D/GUILayout.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace tzw;
namespace
{
void check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void checkFlow()
{
    GUIFlowLayout layout;
    const std::vector<float> widths{0, 80, 80, 80, 0};
    layout.arrange(260, 10, widths);
    check(layout.rows == 3 && layout.cells[4].row == 2, "stack and grid share a row");
    check(layout.hit(3, 0) == 0 && layout.hit(95, 1) == 2 && layout.hit(190, 1) == 3, "wrong grid hit");
    check(layout.hit(85, 1) == -1 && layout.hit(260, 0) == -1, "spacing captures input");
    layout.arrange(170, 10, widths);
    check(layout.rows == 4 && layout.hit(5, 2) == 3 && layout.hit(100, 2) == -1, "incomplete grid row on resize");
    layout.arrange(30, 10, widths);
    check(layout.rows == 5 && layout.cells[2].width == 30 && layout.cells[2].x == 0,
          "small window clips controls");
    layout.arrange(20, 0, {});
    check(layout.rows == 0 && layout.hit(0, 0) == -1, "stale cells in empty layout");
}

bool overlaps(GUILayoutRect a, GUILayoutRect b)
{
    return a.origin.x < b.origin.x + b.size.x && b.origin.x < a.origin.x + a.size.x &&
           a.origin.y < b.origin.y + b.size.y && b.origin.y < a.origin.y + a.size.y;
}
void checkSplit()
{
    auto wide = splitForInspector({1024, 768}, 330, {390, 480}, 10);
    check(!wide.stacked && wide.main.size.x >= 330 && !overlaps(wide.main, wide.detail),
          "side inspector obscures canvas");
    auto narrow = splitForInspector({400, 600}, 330, {390, 480}, 10);
    check(narrow.stacked && narrow.main.origin.y > narrow.detail.origin.y && !overlaps(narrow.main, narrow.detail),
          "narrow canvas must stack above its inspector");
}
void checkDropDown()
{
    GUILayoutRect anchor{{15, 250}, {105, 22}};
    auto popup = placeDropDown(anchor, {300, 400}, 15);
    check(popup.rows == 8 && popup.bounds.origin.y + popup.bounds.size.y == anchor.origin.y,
          "popup opens below the anchor");
    anchor.origin = {270, 10};
    popup = placeDropDown(anchor, {300, 150}, 20);
    check(popup.rows == 4 && popup.bounds.origin.y == 32 && popup.bounds.origin.x + popup.bounds.size.x == 300,
          "popup opens above and stays inside viewport");
    popup = placeDropDown(anchor, {80, 12}, 3);
    check(popup.rows == 1 && popup.bounds.size.x == 80 && popup.bounds.origin.y == 0 && popup.bounds.size.y == 12,
          "tiny viewport clips popup");
    check(placeDropDown(anchor, {300, 150}, 0).rows == 0, "empty popup has no rows");
}
void checkDock()
{
    const GUIAnchor bottom{{.5f, 0}, {.5f, 0}, {0, 12}};
    for (float width : {320.f, 640.f, 1024.f, 1920.f})
    {
        for (int tabs : {3, 4})
        {
            auto panel = layoutTabbedToolbar(tabs, 5, {65, 54}, width - 20);
            check(panel.buttons.size() == tabs + 5 && panel.size.x <= width - 20, "tabbed toolbar does not fit");
            for (size_t i = 0; i < panel.buttons.size(); ++i)
            {
                const auto& rect = panel.buttons[i];
                check(rect.origin.x >= 0 && rect.origin.y >= 0 && rect.origin.x + rect.size.x <= panel.size.x &&
                      rect.origin.y + rect.size.y <= panel.size.y, "tabbed toolbar item clipped");
                if (i >= tabs)
                    check(rect.origin.y + rect.size.y < panel.buttons[tabs-1].origin.y, "tabs below items");
                for (size_t j = 0; j < i; ++j)
                    check(!overlaps(rect, panel.buttons[j]), "overlapping tabs or item buttons");
            }
        }
        auto layout = layoutToolbar(7, {62, 56}, width - 20);
        vec2 pos = bottom.origin(layout.size, {width, 600});
        check(pos.y == 12 && pos.x * 2 + layout.size.x == width, "toolbar lost its bottom anchor");
        check(layout.buttons.size() == 7 && layout.size.x <= width, "toolbar clipped on resize");
        for (size_t i = 0; i < layout.buttons.size(); ++i)
            for (size_t j = 0; j < i; ++j)
                check(!overlaps(layout.buttons[i], layout.buttons[j]), "toolbar buttons overlap");
    }
    check(bottom.origin({310, 71}, {128, 60}).y == 0, "oversized HUD origin");
    vec2 viewport{640, 480};
    vec2 size{200, 90};
    std::vector<GUILayoutRect> placed;
    for (auto dock : {GUIDock::TopLeft, GUIDock::Top, GUIDock::Top, GUIDock::BottomRight})
    {
        auto p = dockWindow(dock, size, viewport, 10, placed);
        GUILayoutRect panel{p, size};
        for (auto existing : placed)
            check(!overlaps(panel, existing), "docked panels overlap");
        check(p.x >= 0 && p.y >= 0 && p.x + size.x <= viewport.x && p.y + size.y <= viewport.y, "offscreen panel");
        placed.push_back(panel);
    }
    auto p = dockWindow(GUIDock::Center, viewport, viewport, 10, {});
    check(p.x == 0 && p.y == 0, "full viewport panel is not reachable");
}
}
int main()
{
    try
    {
        checkFlow();
        checkDock();
        checkSplit();
        checkDropDown();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
