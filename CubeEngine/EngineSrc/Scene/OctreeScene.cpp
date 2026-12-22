#include "OctreeScene.h"
#include "../Interface/Drawable3D.h"
#include <algorithm>
#include <cassert>
#include "3D/Primitive/CubePrimitive.h"
#include "Base/TAssert.h"
#define MAX_DEEP 5
namespace tzw {
OctreeNode::OctreeNode()
{
    for(int i =0;i<8;i++)
    {
        m_child[i] = nullptr;
    }
}

OctreeScene::OctreeScene(): m_root(nullptr)
{
}

void OctreeScene::init(AABB range)
{
    m_root = new OctreeNode();
    m_root->aabb = range;
	m_nodeList.push_back(m_root);
    subDivide(m_root,1);
}

void OctreeScene::subDivide(OctreeNode *node, int level)
{
    if(level> MAX_DEEP) {return;}
    auto subAABBList = node->aabb.split8();
    for(int i =0;i<8;i++)
    {
		auto child = new OctreeNode();
        child->m_index = static_cast<int>(m_nodeList.size());
		m_nodeList.push_back(child);
        child->aabb = subAABBList[i];
		node->m_child[i] = child;
        subDivide(child,level + 1 );
    }
}

bool OctreeScene::isInOctree(Drawable3D * obj)
{
	return m_objSet.find(obj) != m_objSet.end();
}

OctreeNode* OctreeScene::getNodeByIndex(int index)
{
	return m_nodeList[index];
}

void OctreeScene::addObj(Drawable3D *obj)
{
    if (addObj_R(m_root, obj)) m_objSet.insert(obj);
}

bool OctreeScene::addObj_R(OctreeNode *node, Drawable3D *obj)
{
    if (!node->aabb.isCanCotain(obj->getAABB())) return false;
    if (node->m_child[0])
    {
        for (auto* child : node->m_child)
            if (addObj_R(child, obj)) return true;
    }

    node->m_drawlist.push_back(obj);
    obj->setOctNodeIndex(node->m_index);
    return true;
}

void OctreeScene::removeObj(Drawable3D *obj)
{
    if (!m_objSet.erase(obj)) return;
    auto& list = getNodeByIndex(obj->getOctNodeIndex())->m_drawlist;
    list.erase(std::find(list.begin(), list.end(), obj));
    obj->setOctNodeIndex(-1);
}

bool OctreeScene::hitByRay_R(OctreeNode *node, const Ray &ray, vec3 &hitPoint)
{
    vec3 result;
    if(ray.intersectAABB(node->aabb,nullptr,result))
    {
        //check self
        for(int i =0;i<node->m_drawlist.size();i++)
        {
            Drawable3D * obj = node->m_drawlist[i];
            if(ray.intersectAABB(obj->getAABB(),nullptr,hitPoint))
            {
                return true;
            }
        }
        //check sub
        if(!node->m_child[0]) return false; // is terminal
        for(int i = 0;i<8;i++)
        {
            if(hitByRay_R(node->m_child[i],ray,hitPoint))
            {
                return true;
            }
        }
        return false;
    }else
    {
        return false;
    }
}

void OctreeScene::updateObj(Drawable3D *obj)
{
    if (isInOctree(obj))
    {
        OctreeNode* node = getNodeByIndex(obj->getOctNodeIndex());
        if (node->aabb.isCanCotain(obj->getAABB())) return;
        removeObj(obj);
    }
    addObj(obj);
}


bool OctreeScene::hitByRay(const Ray &ray, vec3 &hitPoint)
{
    return hitByRay_R(m_root,ray,hitPoint);
}

void OctreeScene::getRange(std::vector<Drawable3D *> *list, uint32_t drawableFlag, DrawPassTypeMask drawPassMask,  AABB aabb)
{
    auto test = [&aabb](const AABB& targetAABB){vec3 noNeedVar; return aabb.isIntersect(targetAABB, noNeedVar);};
    cullingImp_R(m_root,drawableFlag, drawPassMask, list,test);
}

int OctreeScene::getAmount()
{
    return getAmount_R(m_root);
}

int OctreeScene::getAmount_R(OctreeNode *node)
{
    int the_size = node->m_drawlist.size();
    if(!node->m_child[0]) return the_size;
    for(int i =0;i<8;i++)
    {
        the_size += getAmount_R(node->m_child[i]);
    }
    return the_size;
}
void OctreeScene::cullingImp_R(OctreeNode *node, uint32_t itemFlags, DrawPassTypeMask drawPassMask, std::vector<Drawable3D *> *list, const std::function<bool(const AABB&)>& testFunc)
{
	if(testFunc(node->aabb))
    {
        //put self
        for(auto drawObj : node->m_drawlist)
        {
            if((drawObj->getDrawableFlag() & itemFlags) && drawObj->getDrawPassForRequest(drawObj->getMaterial(), drawPassMask))
            {
        		if(testFunc(drawObj->getAABB()))
	            {
	                list->push_back(drawObj);
	            }
            }
        }
        //check sub
        if(!node->m_child[0]) return;
        for(int i =0;i<8;i++)
        {
            cullingImp_R(node->m_child[i], itemFlags, drawPassMask, list, testFunc);
        }
    }
}




} // namespace tzw

