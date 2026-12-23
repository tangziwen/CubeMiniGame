#pragma once
#include "Math/vec4.h"

namespace tzw
{
class EditorController;

class BuilderFeedback
{
  public:
    enum class Icon
    {
        Arrow, Bulldozer, RemovePart, Track, RoutePoint, IncludeTrack, BlockedTrack, AddStop, RemoveStop,
        Raise, Lower, Flatten, Smooth, DigSphere, FillSphere, DigBox, FillBox, Paint, Slope, Water, Drain,
        Plant, Path, ErasePlants, Sample, Assign, Pivot, Copy, Row, Rectangle
    };

    enum class Theme { Neutral, Terrain, Water, Vegetation, Build, Rail, Station, Line, Train, Removal };
    struct Tool
    {
        Icon cursor = Icon::Arrow;
        Theme theme = Theme::Neutral;
        const char* action = nullptr;
    };
    static Tool choose(EditorController& editor);
    static vec4 color(Theme theme);
    static const char* category(Theme theme);
    void updateCursor(Icon icon);

  private:
    Icon m_current = Icon::Arrow;
};
}
