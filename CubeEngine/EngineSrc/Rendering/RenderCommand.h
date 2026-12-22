#ifndef TZW_RENDERCOMMAND_H
#define TZW_RENDERCOMMAND_H
#include "../Interface/DepthPolicy.h"
#include "../Math/Matrix44.h"
#include "Rendering/DrawPass.h"
#include "MeshRenderProxy.h"
#include <memory>

namespace tzw {
class Mesh;
class MaterialBinding;
class MaterialRenderProxy;
class InstancedMesh;
struct TransformationInfo{
    vec4 tint = vec4(1, 1, 1, 1);
    Matrix44 m_worldMatrix;
    Matrix44 m_viewMatrix;
    Matrix44 m_projectMatrix;
};

class RenderCommand
{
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

    RenderCommand(Mesh* mesh, MaterialBinding* material, DrawPassTypeMask drawPassMask,
        PrimitiveType primitiveType = PrimitiveType::TRIANGLES, RenderBatchType batchType = RenderBatchType::Single);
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
    MaterialBinding * getMat() const;
    void setMat(MaterialBinding * newMat);
    Mesh * getMesh() const;
    MeshRenderProxy m_meshProxy;
    // Keep replaceable resources alive independently of the object that supplied them.
    void retainResources(const std::shared_ptr<Mesh>& mesh, const std::shared_ptr<MaterialRenderProxy>& material)
    {
        m_meshOwner = mesh;
        m_materialOwner = material;
    }
    void setOutlineEnabled(bool enabled) { m_outlineEnabled = enabled; }
    bool isOutlineEnabled() const { return m_outlineEnabled; }
	void setOutlineColor(const vec4& outlineColor);
	const vec4& outlineColor() const;
private:
    std::shared_ptr<Mesh> m_meshOwner;
    std::shared_ptr<MaterialRenderProxy> m_materialOwner;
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
