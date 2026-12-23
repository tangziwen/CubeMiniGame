#include "GUITitledFrame.h"
#include "../Font/FontMgr.h"
#include "GUIStyleMgr.h"
#include "../Event/EventMgr.h"
#include "../Engine/EngineDef.h"
#include "GUIWindowMgr.h"
#include "Engine/Engine.h"
#include <algorithm>
#define BORDER_LEFT 0
#define BORDER_RIGHT 1
#define BORDER_BOTTOM 2
#define BORDER_TOP 3

#include "../Scene/SceneMgr.h"
namespace tzw {

GUIWindow *GUIWindow::create(std::string titleText, vec4 color, vec2 size)
{
    auto frame = new GUIWindow();
    frame->initLabel();
    frame->initBorders();
    frame->initCloseBtn();
    frame->setColor(color);
    frame->setContentSize(size);
    frame->setTitle(titleText);
    return frame;
}

GUIWindow *GUIWindow::create(std::string titleText, vec2 size)
{
    return GUIWindow::create(titleText,GUIStyleMgr::shared()->defaultPalette()->backGroundColor,size);
}

GUIWindow::GUIWindow()
{
    GUIWindowMgr::shared()->track(this);
    EventMgr::shared()->addNodeEventPriorityListener(this,this);
    setIsSwallow(true);
}

std::string GUIWindow::title() const
{
    return m_title;
}

void GUIWindow::setTitle(const std::string &title)
{
    m_title = title;
    m_layoutDirty = true;
    m_label->setString(title);

    m_label->setPos2D(vec2(15,7));
}

void GUIWindow::setContentSize(const vec2 &contentSize)
{
    m_layoutDirty = true;
    GUIFrame::setContentSize(contentSize);
    m_labelFrame->setContentSize({m_contentSize.x,TitleHeight});
    m_labelFrame->setPos2D(vec2(0,m_contentSize.y));
    if(m_borders[0])adjustBorders();
    if(m_closeBtn)adjustCloseBtn();
}

vec2 GUIWindow::getOuterContentSize()
{
    return getContentSize() + vec2(0, m_tooltip ? 0.f : TitleHeight);
}

GUIWindow::~GUIWindow()
{
    GUIWindowMgr::shared()->remove(this);
    EventMgr::shared()->removeNodeEventListener(this);
}

void GUIWindow::setIsVisible(bool visible)
{
    if (getIsVisible() == visible)
        return;
    if (!visible)
        GUIWindowMgr::shared()->releaseInput(this);
    if (m_tooltip)
    {
        m_openTime = m_hoverTime = 0;
        m_tooltip->setIsVisible(false);
    }
    Drawable2D::setIsVisible(visible);
    m_layoutDirty = true;
    if (m_docked)
        GUIWindowMgr::shared()->arrangeWindows();
}

bool GUIWindow::onMouseRelease(int, vec2)
{
    m_isDraging = false;
    return false;
}

bool GUIWindow::onMousePress(int button, vec2 pos)
{
    if (!contains(pos))
        return false;
    GUIWindowMgr::shared()->focus(this);
    m_isDraging = button == TZW_MOUSE_BUTTON_LEFT && m_isDragable && m_labelFrame->isInTheRect(pos);
    m_preMousePos = pos;
    return true;
}

bool GUIWindow::onMouseMove(vec2 pos)
{
    if (!m_isDraging)
        return false;
    vec2 next = getPos2D() + (pos - m_preMousePos);
    m_preMousePos = pos;
    if (m_docked)
    {
        m_moved = true;
        const auto screen = Engine::shared()->winSize(), size = getOuterContentSize();
        next.x = std::clamp(next.x, 0.f, std::max(0.f, screen.x - size.x));
        next.y = std::clamp(next.y, 0.f, std::max(0.f, screen.y - size.y));
    }
    setPos2D(next);
    return true;
}

void GUIWindow::initLabel()
{
    m_label = LabelNew::create(" ",FontMgr::shared()->getTitleFont());
	m_label->setColor(GUIStyleMgr::shared()->defaultPalette()->titleColor);
    m_labelFrame = GUIFrame::create(vec4(33.0/255,33.0/255,37.0/255,1.0));
    m_labelFrame->addChild(m_label);
    addChild(m_labelFrame);
}

void GUIWindow::initCloseBtn()
{
    m_isShowCloseBtn = true;
    m_closeBtn = Button::create("X");
    m_closeBtn->setFrameSize(vec2(25,25));
    addChild(m_closeBtn);
    m_closeBtn->setOnBtnClicked([this](Button * button)
    {
        (void)button;
        this->setIsVisible(false);
    });
}

void GUIWindow::initBorders()
{
    for (int i =0; i<4; i++)
    {
        m_borders[i] = GUIFrame::create(vec4(33.0/255,33.0/255,37.0/255,1.0));
        this->addChild(m_borders[i]);
    }
}

void GUIWindow::adjustBorders()
{
    m_borders[BORDER_LEFT]->setContentSize(vec2(3,m_contentSize.y));
    m_borders[BORDER_RIGHT]->setContentSize(vec2(3,m_contentSize.y));
    m_borders[BORDER_RIGHT]->setPos2D(m_contentSize.x - 3,0);
    m_borders[BORDER_TOP]->setContentSize(vec2(m_contentSize.x,3));
    m_borders[BORDER_TOP]->setPos2D(0,m_contentSize.y - 3);
    m_borders[BORDER_BOTTOM]->setContentSize(vec2(m_contentSize.x,3));
}

void GUIWindow::adjustCloseBtn()
{
    m_closeBtn->setPos2D(m_contentSize.x - 35,m_contentSize.y);
}

bool GUIWindow::getIsShowCloseBtn() const
{
    return m_closeBtn && m_isShowCloseBtn;
}

void GUIWindow::setIsShowCloseBtn(bool isShowCloseBtn)
{
    m_isShowCloseBtn = isShowCloseBtn;
    if(!m_closeBtn)return;
    if(!m_isShowCloseBtn)
    {
        m_closeBtn->setIsVisible(false);
    }else
    {
        m_closeBtn->setIsVisible(true);
    }
}

tzw::Button * GUIWindow::getCloseBtn()
{
	return m_closeBtn;
}

bool GUIWindow::getIsDragable() const
{
    return m_isDragable;
}

void GUIWindow::setIsDragable(bool isDragable)
{
    m_isDragable = isDragable;
}

bool GUIWindow::getIsFocus() const
{
    return m_isFocus;
}

void GUIWindow::setIsFocus(bool isFocus)
{
    m_isFocus = isFocus;
}

} // namespace tzw
