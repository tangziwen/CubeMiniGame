#ifndef TZW_OCTREESCENE_H
#define TZW_OCTREESCENE_H

#include <functional>
#include <vector>

#include "../Math/AABB.h"
#include "../Math/Ray.h"
#include "Rendering/DrawPass.h"
#include "Rendering/RenderViewType.h"
#include <unordered_set>
namespace tzw {
class Drawable3D;
struct OctreeNode
{
    OctreeNode();
    AABB aabb;
    std::vector<Drawable3D *> m_drawlist;
    OctreeNode * m_child[8];
    int m_index = 0;
};

class OctreeScene
{
public:
    OctreeScene();
    void init(AABB range);
    void addObj(Drawable3D * obj);
    void removeObj(Drawable3D * obj);
    void updateObj(Drawable3D * obj);
    bool hitByRay(const Ray &ray, vec3 &hitPoint);
    void getRange(std::vector<Drawable3D *> * list, uint32_t flags, DrawPassTypeMask drawPassMask, AABB aabb);
    int getAmount();
	bool isInOctree(Drawable3D * obj);
	OctreeNode * getNodeByIndex(int index);
private:
    int getAmount_R(OctreeNode * node);
    void cullingImp_R(OctreeNode * node, uint32_t itemFlags, DrawPassTypeMask drawPassMask, std::vector<Drawable3D *> * list, const std::function<bool(const AABB&)>& testFunc);
    OctreeNode * m_root;
    bool addObj_R(OctreeNode * node,Drawable3D * obj);
    bool hitByRay_R(OctreeNode * node,const Ray &ray, vec3 & hitPoint);
    void subDivide(OctreeNode * node,int level);
	std::unordered_set<Drawable3D *> m_objSet;
	std::vector<OctreeNode *> m_nodeList;
};

} // namespace tzw

#endif // TZW_OCTREESCENE_H
