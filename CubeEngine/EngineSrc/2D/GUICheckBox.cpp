#include "GUICheckBox.h"
#include "Font/FontMgr.h"
namespace tzw
{
GUICheckBox* GUICheckBox::create(std::string text)
{
    auto* box = new GUICheckBox();
    box->initIndicator(std::move(text), GUIShape::Kind::Rectangle);
    return box;
}
void GUICheckBox::initIndicator(std::string text, GUIShape::Kind kind)
{
    initText(text, FontMgr::shared()->getSmallFont());
    m_outline = GUIShape::create(kind, GUIShape::Fill::Outline, {14, 14}, {.75f, .8f, .84f, 1}, 1.5f);
    m_mark = GUIShape::create(kind, GUIShape::Fill::Solid, {8, 8}, {.42f, .88f, .9f, 1});
    addChild(m_outline);
    m_outline->addChild(m_mark);
    m_mark->setPos2D(3, 3);
    m_mark->setIsVisible(false);
    setCaptionInset(23);
    setButtonFrameVisible(false);
    fitCaptionToFrame();
    setContentSize(getFrameSize() + vec2(20, 0));
    setOnBtnClicked([this](Button*) { activate(); });
}
void GUICheckBox::setContentSize(const vec2& size)
{
    Button::setContentSize(size);
    if (m_outline)
        m_outline->setPos2D(4, (size.y - 14) * .5f);
}
void GUICheckBox::setEnable(bool enabled)
{
    if (isEnable() == enabled)
        return;
    Button::setEnable(enabled);
    m_outline->setColor(enabled ? vec4(.75f, .8f, .84f, 1) : vec4(.4f, .4f, .4f, 1));
    m_mark->setColor(enabled ? vec4(.42f, .88f, .9f, 1) : vec4(.4f, .4f, .4f, 1));
}
void GUICheckBox::setChecked(bool checked)
{
    m_checked = checked;
    m_mark->setIsVisible(checked);
}
void GUICheckBox::notifyChecked(bool checked)
{
    setChecked(checked);
    auto changed = m_changed;
    if (changed)
        changed(checked);
}
void GUICheckBox::activate()
{
    notifyChecked(!isChecked());
}
}
