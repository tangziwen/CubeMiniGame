#pragma once

#include "../Math/AABB.h"
#include "Drawable.h"
#include "DepthPolicy.h"
#include "../Math/t_Sphere.h"
#include "../Collision/ColliderEllipsoid.h"
#include "Utility/log/Log.h"
#include "Rendering/DrawPass.h"
#include "Rendering/RenderViewType.h"
#include <memory>
namespace tzw {
struct DrawableFrame;
struct DrawableProxy;
struct DrawableState;
class Ray;
class OctreeScene;
class SceneCuller;
enum class DrawableFlag
{
	Drawable = 1 << 1,
    PointLight = 1 << 2,
	Instancing = 1 << 3,

	All = -1,//all bits are 1
};
class Drawable3D : public Drawable
{
	friend class OctreeScene;
	friend class SceneCuller;
public:
    Drawable3D();
    // Callbacks still require the original game-thread, per-view submission.
    bool usesRenderProxy() const
    {
        return m_drawableProxy && !onSubmitDrawCommand && m_drawableFlag == static_cast<uint32_t>(DrawableFlag::Drawable);
    }
    virtual void syncRenderProxy(DrawableFrame& frame) {}
    size_t precedingProxies() const { return m_precedingProxies; }
    virtual ~Drawable3D();
    virtual AABB localAABB() const;
    virtual void setLocalAABB(const AABB &localAABB);
    virtual AABB getAABB();
    virtual NodeType getNodeType();
    virtual bool intersectByAABB(const AABB & other, vec3 &overLap);
    virtual Drawable3D * intersectByRay(const Ray & ray,vec3 &hitPoint);
    virtual bool intersectBySphere(const t_Sphere & sphere, std::vector<vec3> &hitPoint);
    virtual void reCache();
    void reCacheAABB();
	bool getIsHitable() const;
	void setIsHitable(bool val);
	virtual void setUpCommand(RenderCommand & command);
	int setOctNodeIndex(int index);
	int getOctNodeIndex();
	virtual Mesh * getMesh(int index);
	virtual Mesh * getMesh();
	virtual int getMeshCount();
	void setColor(vec4 newColor) override;
	uint32_t getDrawableFlag() const;
	void setDrawableFlag(const uint32_t drawableFlag);
	DrawPassTypeMask getDrawPassMask(MaterialBinding* materialHint = nullptr) const;
	DrawPassTypeMask getDrawPassForRequest(MaterialBinding* materialHint, DrawPassTypeMask requestedDrawPassMask) const;
	void setDrawPassMask(DrawPassTypeMask drawPassMask)
	{
		m_drawPassMask = drawPassMask;
	}
	void setOutlineEnabled(bool enabled);
	bool isOutlineEnabled() const;
	void setOutlineColor(vec4 color);
	vec4 outlineColor() const;
	void setCastShadow(bool enabled);
	bool isCastShadow() const;
	void setReceiveShadow(bool enabled);
	bool isReceiveShadow() const;
	virtual void getInstancedData(std::vector<InstanceRendereData> & dataList);
	bool acceptsRenderView(RenderViewType viewType) const;
private:
    size_t m_precedingProxies = 0;

protected:
    DrawableState& captureProxyState(DrawableFrame& frame);
    std::shared_ptr<DrawableProxy> m_drawableProxy;
	void setAcceptsRenderView(RenderViewType viewType, bool enabled);
    AABB m_localAABB;
    AABB m_worldAABBCache;
	bool m_isHitable;
	int m_octNodeIndex;
	uint32_t m_drawableFlag;
	DrawPassTypeMask m_drawPassMask;
	uint32_t m_renderViewMask;
	bool m_castShadow;
	bool m_receiveShadow;
	bool m_outlineEnabled;
	vec4 m_outlineColor;
};

class Drawable3DGroup
{
public:
    Drawable3DGroup(Drawable3D ** obj,int count);
	Drawable3DGroup();
	void init(Drawable3D ** obj, int count);
    Drawable3D *hitByRay(const Ray& ray,vec3 & hitPoint) const;
    bool hitByAABB(AABB & aabb, vec3 &minmalOverLap);
    bool hitBySphere(t_Sphere & sphere, std::vector<vec3> &hitPoint);
    void checkCollide(ColliderEllipsoid * package);
private:
    std::vector<Drawable3D * >m_list;
};

} // namespace tzw

