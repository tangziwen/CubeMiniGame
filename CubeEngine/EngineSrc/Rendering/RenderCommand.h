#ifndef TZW_RENDERCOMMAND_H
#define TZW_RENDERCOMMAND_H
#include "../Interface/DepthPolicy.h"
#include "../Math/Matrix44.h"
#include "Mesh/InstanceData.h"
#include "Rendering/DrawPass.h"
#include <vector>

namespace tzw {
class Mesh;
class MaterialBinding;
class InstancedMesh;
struct InstanceRendereData
{
	InstanceData data;
    MaterialBinding * material;
    Mesh * m_mesh;
	DrawPassTypeMask drawPassMask = DrawPassType::Unset;
};
struct TransformationInfo{
    vec4 tint = vec4(1, 1, 1, 1);
    Matrix44 m_worldMatrix;
    Matrix44 m_viewMatrix;
    Matrix44 m_projectMatrix;
	std::vector<vec3> m_instancedOffset;
};

class RenderCommand
{
    friend class Renderer;
public:
    enum class PrimitiveType
    {
		Lines,
        TRIANGLES,
        TRIANGLE_STRIP,
        PATCHES,
    };
    enum class RenderBatchType
    {
        Single,
		Instanced,
    };
    RenderCommand(Mesh * mesh,MaterialBinding * material, void * obj, DrawPassTypeMask drawPassMask, PrimitiveType primitiveType = PrimitiveType::TRIANGLES, RenderBatchType batchType = RenderBatchType::Single);
    void render();

    RenderBatchType batchType() const;
	void setBatchType(const RenderBatchType &type);
    unsigned int Zorder() const;
    void setZorder(unsigned int Zorder);

    PrimitiveType primitiveType() const;
    void setPrimitiveType(const PrimitiveType &primitiveType);

	DepthPolicy depthTestPolicy() const;
	void setDepthTestPolicy(const DepthPolicy &depthTestPolicy);
	TransformationInfo m_transInfo;
	DrawPassTypeMask getDrawPassMask() const;
	void setDrawPassMask(DrawPassTypeMask drawPassMask);
	void addDrawPass(DrawPassTypeMask drawPassMask);
	void removeDrawPass(DrawPassTypeMask drawPassMask);
	bool hasDrawPass(DrawPassTypeMask drawPassMask) const;
	RenderBatchType m_batchType;
	InstancedMesh* getInstancedMesh() const;
	void setInstancedMesh(InstancedMesh* const instancedMesh);
    MaterialBinding * getMat();
    void setMat(MaterialBinding * newMat);
    Mesh * getMesh();
    void * getDrawableObj();
    void setRenderItemKey(void* key) { m_renderItemKey = key; }
    void* renderItemKey() const { return m_renderItemKey ? m_renderItemKey : m_obj; }
    void setOutlineEnabled(bool enabled) { m_outlineEnabled = enabled; }
    bool isOutlineEnabled() const { return m_outlineEnabled; }
	void setOutlineColor(const vec4& outlineColor);
	const vec4& outlineColor() const;
private:
    void *m_obj;
    void* m_renderItemKey = nullptr;
	DrawPassTypeMask m_drawPassMask;
    Mesh * m_mesh;
	InstancedMesh * m_instancedMesh = nullptr;
    MaterialBinding *m_material;
    PrimitiveType m_primitiveType;
    unsigned int m_Zorder;
    DepthPolicy m_depthTestPolicy{};
    bool m_outlineEnabled = false;
	vec4 m_outlineColor;
};

} // namespace tzw

#endif // TZW_RENDERCOMMAND_H
