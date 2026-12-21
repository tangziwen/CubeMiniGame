#ifndef TZW_MODEL_H
#define TZW_MODEL_H

#include "../../Interface/Drawable3D.h"
#include "../../Mesh/Mesh.h"
#include "../Effect/Effect.h"
#include <memory>

namespace tzw {
struct DrawableProxy;
struct DrawableFrame;
class Model : public Drawable3D
{
public:
    friend class ModelLoader;
    Model();
    void initWithFile(std::string modelFilePath, bool useCache = false);
    static Model * create(std::string modelFilePath, bool useCache = false);
    void setUpCommand(RenderCommand& command) override;
	void submitDrawCmd(DrawPassTypeMask drawPassMask, RenderQueue * queues, int requirementArg) override;
	Mesh * getMesh(int id) override;
	Mesh * getMesh() override;
	MaterialBinding* getMat(int index) const;
    void setSlotMaterial(int index, MaterialBinding* material);
    MaterialInstance* getOrCreateMaterialInstance(int index);
	MaterialBinding * getMaterial() const override;
	void setMaterial(MaterialInstance * mat) override;
	void setColor(vec4 color) override;
	std::vector<Mesh * > getMeshList();
	void setMeshList(std::vector<Mesh * > newMeshList);
	int addExtraMeshList(std::vector<Mesh * >newMeshList);
	int getMeshCount() override;
	int getMatCount();
private:
    void submitProxy(DrawableFrame& frame, RenderQueue& queue, DrawPassTypeMask requestedMask);
    std::shared_ptr<DrawableProxy> m_drawableProxy;
    bool m_proxyDirty = true;
    std::vector<Mesh *> m_meshList;
    std::vector<MaterialBinding*> m_materialSlots;
    struct SlotInstance
    {
        std::shared_ptr<MaterialInstance> instance;
        bool local;
    };
    std::unordered_map<int, SlotInstance> m_slotInstances;
	std::vector<std::vector<Mesh *>> m_extraMeshList;
	int m_currPose;
	std::string filePath;
public:
	int getCurrPose() const;
	void setCurrPose(const int currPose);
};

} // namespace tzw

#endif // TZW_MODEL_H
