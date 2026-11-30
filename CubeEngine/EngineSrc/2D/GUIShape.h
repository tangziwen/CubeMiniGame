#pragma once
#include "GUIFrame.h"

namespace tzw
{
class GUIShape : public GUIFrame
{
  public:
    enum class Kind
    {
        Rectangle,
        Circle,
        Triangle
    };
    enum class Fill
    {
        Solid,
        Outline
    };
    static GUIShape* create(Kind kind, Fill fill, vec2 size, vec4 color, float stroke = 1);
    void setFill(Fill fill);
    void setStroke(float stroke);
    void setRenderRect() override;

  private:
    Kind m_kind = Kind::Rectangle;
    Fill m_fill = Fill::Solid;
    float m_stroke = 1;
};
}
