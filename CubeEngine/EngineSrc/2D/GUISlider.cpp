#include "GUISlider.h"
#include "Sprite.h"
#include "Font/FontMgr.h"
#include <algorithm>
#include <cstdio>

namespace tzw
{
GUISlider* GUISlider::create()
{
    auto* slider = new GUISlider();
    slider->initText(" ", FontMgr::shared()->getSmallFont());
    slider->m_fill = Sprite::createWithColor({0.1f, 0.39f, 0.46f, 1}, {1, 2});
    slider->addChild(slider->m_fill);
    slider->fitCaptionToFrame();
    slider->setContentSize({160, 22});
    return slider;
}
GUISlider::~GUISlider()
{
    if (m_fill)
    {
        detachChild(m_fill);
        m_fill->setParent(nullptr);
        delete m_fill;
    }
}
void GUISlider::bind(std::string caption, float value, float low, float high, int precision,
                     std::function<void(float)> adjust)
{
    m_caption = std::move(caption);
    m_low = low;
    m_high = high;
    m_value = value;
    m_precision = precision;
    m_adjust = std::move(adjust);
    display();
}
void GUISlider::display()
{
    char text[64];
    std::snprintf(text, sizeof(text), "%.*f", m_precision, m_value);
    setCaption(m_caption + "   " + text);
    auto size = getFrameSize();
    float fraction = m_low == m_high ? 0.f : std::clamp((m_value - m_low) / (m_high - m_low), 0.f, 1.f);
    float width = std::max(1.f, size.x * fraction);
    m_fill->setContentSize({width, 2});
    m_fill->setPos2D(width / 2, 2);
}
void GUISlider::setContentSize(const vec2& size)
{
    Button::setContentSize(size);
    if (m_fill)
        display();
}
void GUISlider::adjustAt(float x)
{
    if (!isEnable())
        return;
    float fraction = std::clamp((x - getWorldPos2D().x) / std::max(1.f, getFrameSize().x), 0.f, 1.f);
    m_value = m_low + fraction * (m_high - m_low);
    display();
    auto adjust = m_adjust;
    if (adjust)
        adjust(m_value);
}
bool GUISlider::onMousePress(int button, vec2 pos)
{
    m_dragging = button == TZW_MOUSE_BUTTON_LEFT && isEnable() && getFrameBG()->isInTheRect(pos);
    if (m_dragging)
        adjustAt(pos.x);
    return m_dragging;
}
bool GUISlider::onMouseMove(vec2 pos)
{
    if (m_dragging)
        adjustAt(pos.x);
    return m_dragging;
}
bool GUISlider::onMouseRelease(int, vec2)
{
    bool consumed = m_dragging;
    m_dragging = false;
    return consumed;
}
}
