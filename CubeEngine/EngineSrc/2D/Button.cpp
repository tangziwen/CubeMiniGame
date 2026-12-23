#include "Button.h"
#include "Sprite.h"
#include "GUIWindowMgr.h"
#include "Technique/MaterialPool.h"
#include <cstdint>
#include <algorithm>
#include "../Font/FontMgr.h"
#include "../Event/EventMgr.h"
#include "GUIStyleMgr.h"

#define BORDER_LEFT 0
#define BORDER_RIGHT 1
#define BORDER_BOTTOM 2
#define BORDER_TOP 3
namespace tzw
{
Button::Button():
    m_isTouched(false)
{
    EventMgr::shared()->addNodeEventPriorityListener(this,this);
    setIsSwallow(true);
}

Button *Button::create(std::string str, Font* font)
{
    Button * btn = new Button();
    btn->initText(str,font);
    return btn;
}

void Button::initText(const std::string& str,Font* font)
{
    init();
    m_type = Type::SimpleText;
    m_label = LabelNew::create(str,font ? font : FontMgr::shared()->getDefaultFont());
    m_label->setAnchorPoint(vec2(0.5,0.5));
    m_frameBG = GUIFrame::create(GUIStyleMgr::shared()->defaultPalette()->buttonFrameColor);
    addChild(m_label);
    addChild(m_frameBG);
    m_frameBG->setLocalPriority(0);
    m_label->setLocalPriority(1);
    setStr(str);
}

Button *Button::create(vec4 color, vec2 Size)
{
    Button * btn = new Button();
    btn->init();
    btn->m_type = Type::SimpleFrame;
    btn->m_label = nullptr;
    btn->m_frameBG = GUIFrame::create(color,Size);
    btn->addChild(btn->m_frameBG);
    btn->m_frameBG->setLocalPriority(0);
    //btn->setContentSize(Size);
    btn->adjustBorders();
    return btn;
}

Button::~Button()
{
    GUIWindowMgr::shared()->forgetControl(this);
    EventMgr::shared()->removeNodeEventListener(this);
    if (m_icon)
    {
        detachChild(m_icon);
        m_icon->setParent(nullptr);
        delete m_icon;
    }
}

void Button::setButtonFrameVisible(bool visible)
{
    m_frameBG->setIsVisible(visible);
    for(auto* border:m_borders)border->setIsVisible(visible);
}
void Button::setCaption(const std::string& text)
{
    m_label->setString(text);
    fitCaption();
}

void Button::setToolStyle(bool selected, const std::string& tip)
{
    m_tool = true;
    m_selected = selected;
    m_tip = tip;
    for (GUIFrame* border : m_borders)
        border->setIsVisible(false);
    m_frameBG->setCornerRadius(12);
    m_label->setColor(selected ? vec4(.14f,.16f,.2f,1) : vec4(1,1,1,1));
    updateToolStyle(false, false);
    fitCaption();
}

void Button::updateToolStyle(bool hover, bool pressed)
{
    vec4 color = m_selected ? vec4(1,.78f,.24f,1) : vec4(.115f,.14f,.18f,.86f);
    if (hover && m_enable)
        color = pressed ? vec4(.88f,.57f,.16f,1)
                        : (m_selected ? vec4(1,.84f,.38f,1) : vec4(.24f,.31f,.35f,.97f));
    const vec4 old = m_frameBG->getColor();
    if (old.x != color.x || old.y != color.y || old.z != color.z || old.w != color.w)
        m_frameBG->setColor(color);
}

void Button::fitCaption()
{
    if (!m_fitCaption || !m_label)
        return;
    if (m_tool)
    {
        const vec2 size = getFrameSize();
        const float width = std::max(1.f, m_label->getContentSize().x);
        const float scale = std::clamp((size.x - 6) / width, .01f, 1.f);
        m_label->setAnchorPoint({0, 0});
        m_label->setScale(scale, scale, 1);
        m_label->setPos2D((size.x - width * scale) * .5f, m_icon ? 7.f : size.y / 2 - 5);
        if (m_icon)
            m_icon->setPos2D(size.x * .5f, size.y * .5f + 9);
        return;
    }
    float left = m_icon && m_icon->getIsVisible() ? 28.f : m_captionInset;
    auto size = getFrameSize();
    float scale = std::clamp((size.x - left - m_captionEndInset) / std::max(1.f, m_label->getContentSize().x), .01f, 1.f);
    m_label->setAnchorPoint({0, 0});
    m_label->setScale(scale, scale, 1);
    m_label->setPos2D(left, size.y / 2 - 5);
    if (m_icon)
        m_icon->setPos2D(12, size.y / 2);
}

void Button::setIcon(Texture* texture, vec2 uv0, vec2 uv1)
{
    if (!texture)
    {
        if (m_icon)
            m_icon->setIsVisible(false);
        fitCaption();
        return;
    }
    if (!m_icon)
    {
        m_icon = new Sprite();
        m_icon->initWithTexture(texture);
        addChild(m_icon);
    }
    auto key = "GUIButtonIcon/" + std::to_string(reinterpret_cast<std::uintptr_t>(texture));
    auto* material = MaterialPool::shared()->getMaterialInstanceFromMaterialWithUniqueName("Sprite", key);
    material->ensureUniqueMaterial()->setDrawPassType(DrawPassType::GUI);
    m_icon->setMaterial(material);
    m_icon->setTexture(texture);
    m_icon->setIsVisible(true);
    const float edge = m_tool ? 25.f : 20.f;
    m_icon->setRenderRect({edge, edge}, uv0, uv1, m_tool && m_selected ? vec4(.14f,.16f,.2f,1) : vec4(1,1,1,1));
    fitCaption();
}

void Button::setStr(std::string str)
{
    if(m_type != Type::SimpleText)
        return;
    m_label->setString(str);
    auto CS = m_label->getContentSize() + vec2(8,14);
    m_frameBG->setContentSize(CS);
    Drawable2D::setContentSize(CS);
    m_label->setPos2D(CS.x / 2, CS.y / 2);
    adjustBorders();
}

bool Button::onMouseRelease(int button, vec2 pos)
{
    if(m_enable && m_isTouched)
        {
            if(m_type == Type::SimpleText)
                {
                    m_frameBG->setColor(GUIStyleMgr::shared()->defaultPalette()->buttonFrameColor);
                    auto cs = m_frameBG->getContentSize();
                    m_label->setPos2D(cs.x/2,cs.y/2);
                    fitCaption();
                }

            m_isTouched = false;
            if (m_frameBG->isInTheRect(pos))
                {
                    m_evtBtn = button;
                    m_evtPos = pos;
                    if(m_onBtnClicked)
                        {
                            auto clicked = m_onBtnClicked;
                            clicked(this);
                        }
                    return true;
                }
        }
    return false;
}

bool Button::onMousePress(int button, vec2 pos)
{
    if (m_enable && m_frameBG->isInTheRect(pos))
        {

            if(m_type == Type::SimpleText)
                {
                    m_frameBG->setColor(GUIStyleMgr::shared()->defaultPalette()->buttonFrameColorHightLight);
                    auto cs = m_frameBG->getContentSize();
                    m_label->setPos2D(cs.x/2 + 2,cs.y/2 -2);
                    fitCaption();
                }
            m_isTouched = true;
            return true;
        }
    return false;
}

bool Button::onMouseMove(vec2 pos)
{
    if(m_enable && m_isTouched)
        {
            return true;
        }
    else
        {
            return false;
        }
}

//bool Button::isInTheRect(vec2 touchPos)
//{
//    auto origin = getWorldPos2D();
//    auto contentSize = m_frameBG->getContentSize();
//    touchPos = touchPos - origin;
//    if (touchPos.x >=0 && touchPos.x<= contentSize.x  && touchPos.y >=0 && touchPos.y<= contentSize.y)
//    {
//        return true;
//    }else
//    {
//        return false;
//    }
//}

std::function<void (Button *)> Button::onBtnClicked() const
{
    return m_onBtnClicked;
}

void Button::setOnBtnClicked(const std::function<void (Button *)> &onBtnClicked)
{
    m_onBtnClicked = onBtnClicked;
}

void Button::setContentSize(const vec2 &getContentSize)
{
    Drawable2D::setContentSize(getContentSize);
    setFrameSize(getContentSize);
}

vec2 Button::getContentSize()
{
    return m_frameBG->getContentSize();
}

LabelNew *Button::getLabel() const
{
    return m_label;
}

vec2 Button::getFrameSize()
{
    return m_frameBG->getContentSize();
}

void Button::setFrameSize(vec2 size)
{
    m_frameBG->setContentSize(size);
    adjustBorders();
    if(m_label)
        {
            m_label->setPos2D(size.x/2,size.y/2);
            fitCaption();
        }
}

void Button::manualTrigger()
{
    if(m_enable && m_onBtnClicked)
        {
            auto clicked = m_onBtnClicked;
                            clicked(this);
        }
}

GUIFrame *Button::getFrameBG() const
{
    return m_frameBG;
}

void Button::setEnable(bool isEnable)
{
    bool changed = isEnable != m_enable;
    m_enable = isEnable;
    if (!isEnable) m_isTouched = false;
    if(changed && m_label)
    {
        if(isEnable)
        {
            m_label->setColor(vec4(1, 1, 1, 1));
        }
        else
        {
            m_label->setColor(vec4(0.45, 0.45, 0.45, 1));
        }
    }
}

void Button::init()
{
    initBorders();
}

void Button::adjustBorders()
{
    int border = 2;
    auto cs = m_frameBG->getContentSize();
    m_borders[BORDER_LEFT]->setContentSize(vec2(border,cs.y + 4));

    m_borders[BORDER_LEFT]->setPos2D(-border,-border);

    m_borders[BORDER_RIGHT]->setContentSize(vec2(border,cs.y + 4));
    m_borders[BORDER_RIGHT]->setPos2D(cs.x,-border);

    m_borders[BORDER_TOP]->setContentSize(vec2(cs.x + 4,border));
    m_borders[BORDER_TOP]->setPos2D(-border,cs.y);

    m_borders[BORDER_BOTTOM]->setContentSize(vec2(cs.x + 4,border));
    m_borders[BORDER_BOTTOM]->setPos2D(-border,-border);
}

void Button::initBorders()
{
    for (int i =0; i<4; i++)
        {
            m_borders[i] = GUIFrame::create(vec4(33.0/255,33.0/255,37.0/255,1.0));
            this->addChild(m_borders[i]);
            m_borders[i]->setLocalPriority(1);
        }
}


} // namespace tzw
