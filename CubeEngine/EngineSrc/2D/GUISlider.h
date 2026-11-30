#pragma once

#include "Button.h"

namespace tzw
{
class Sprite;
class GUISlider : public Button
{
  public:
    static GUISlider* create();
    ~GUISlider() override;
    void bind(std::string caption, float value, float low, float high, int precision,
              std::function<void(float)> adjust);
    void adjustAt(float worldX);
    void setContentSize(const vec2& size) override;
    bool onMousePress(int button, vec2 pos) override;
    bool onMouseMove(vec2 pos) override;
    bool onMouseRelease(int button, vec2 pos) override;

  private:
    void display();
    std::string m_caption;
    float m_value = 0, m_low = 0, m_high = 1;
    int m_precision = 2;
    bool m_dragging = false;
    Sprite* m_fill = nullptr;
    std::function<void(float)> m_adjust;
};
}
