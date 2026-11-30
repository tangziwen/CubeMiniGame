#include "BoxContainer.h"
#include "GUILayout.h"
#include "GUIStyleMgr.h"
namespace tzw {

BoxContainer::BoxContainer(): m_frameBG(nullptr)
{
}

BoxContainer *BoxContainer::create(vec2 size, vec2 boxSize)
{
    auto obj = new BoxContainer();
    obj->m_frameBG = GUIFrame::create(GUIStyleMgr::shared()->defaultPalette()->buttonFrameColor);
    obj->m_frameBG->setContentSize(size);
    //obj->addChild(obj->m_frameBG);
    obj->m_boxSize = boxSize;
    return obj;
}

void BoxContainer::insert(Node *theElement)
{
    m_elementList.push_back(theElement);
    addChild(theElement);
}

void BoxContainer::format()
{
    auto cs = m_frameBG->getContentSize();
    int columns=guiColumns(cs.x,m_boxSize.x,5);
    for (size_t i=0;i<m_elementList.size();++i)
        m_elementList[i]->setPos2D((i%columns)*(m_boxSize.x+5),cs.y-m_boxSize.y-(i/columns)*(m_boxSize.y+5));
}

vec2 BoxContainer::boxSize() const
{
    return m_boxSize;
}

void BoxContainer::setBoxSize(const vec2 &boxSize)
{
    m_boxSize = boxSize;
}

vec2 BoxContainer::getContentSize() const
{
    return m_frameBG->getContentSize();
}

void BoxContainer::setContentSize(const vec2 &contentSize)
{
    m_frameBG->setContentSize(contentSize);
    format();
}

} // namespace tzw
