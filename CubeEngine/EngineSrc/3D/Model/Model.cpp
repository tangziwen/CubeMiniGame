#include "Model.h"
#include <stdexcept>

#include "ModelLoader.h"
#include "Rendering/DrawableProxy.h"
#include "../../Scene/SceneMgr.h"
#include "Utility/misc/Tmisc.h"
namespace tzw {

Model::Model():m_currPose(-1)
{

}

void Model::initWithFile(std::string modelFilePath, bool useCache)
{
    ModelLoader::shared()->loadModel(this,modelFilePath, useCache);
    setCamera(g_GetCurrScene()->defaultCamera());
    for(auto mesh : m_meshList)
    {
		mesh->calculateAABB();
		m_localAABB.merge(mesh->getAabb());
	}
    reCache();
    reCacheAABB();
    setIsAccpectOcTtree(true);
}

Model *Model::create(std::string modelFilePath, bool useCache)
{
    auto theModel = new Model();
    theModel->initWithFile(modelFilePath, useCache);
    return theModel;
}

void Model::setUpCommand(RenderCommand& command)
{
    Drawable3D::setUpCommand(command);
    command.m_transInfo.tint = m_color;
}

void Model::submitDrawCmd(DrawPassTypeMask drawPassMask, RenderQueue * queues, int requirementArg)
{
    if (!getIsVisible()) return;
    if (auto* frame = queues->drawableFrame())
    {
        submitProxy(*frame, *queues, drawPassMask);
        return;
    }

    const auto& meshes = m_currPose == -1 ? m_meshList : m_extraMeshList.at(m_currPose);
    for (Mesh* mesh : meshes)
    {
        MaterialBinding* material = getMat(mesh->getMatIndex());
        const DrawPassTypeMask pass = getDrawPassForRequest(material, drawPassMask);
        if (pass == DrawPassType::Unset) continue;
        RenderCommand command(mesh, material, this, pass);
        setUpCommand(command);
        queues->addRenderCommand(command, requirementArg);
    }
}

void Model::submitProxy(DrawableFrame& frame, RenderQueue& queue, DrawPassTypeMask requestedMask)
{
    if (!m_drawableProxy) m_drawableProxy = std::make_shared<DrawableProxy>();
    auto entry = frame.visible.try_emplace(m_drawableProxy.get());
    DrawableFrameData& data = entry.first->second;
    if (entry.second)
    {
        data.proxy = m_drawableProxy;
        data.world = getTransform();
        data.tint = m_color;
        data.outlineColor = m_outlineColor;
        data.outlineEnabled = m_outlineEnabled;
        data.drawPassMask = m_drawPassMask;
        data.castShadow = m_castShadow;
        if (m_proxyDirty)
        {
            const auto& meshes = m_currPose == -1 ? m_meshList : m_extraMeshList.at(m_currPose);
            DrawableFrame::Update& update = frame.updates.emplace_back();
            update.proxy = m_drawableProxy;
            update.sections.reserve(meshes.size());
            for (Mesh* mesh : meshes)
            {
                const int slot = static_cast<int>(mesh->getMatIndex());
                const auto owner = m_slotInstances.find(slot);
                update.sections.push_back({mesh, getMat(slot),
                    owner == m_slotInstances.end() ? nullptr : owner->second.instance});
            }
            m_proxyDirty = false;
        }
    }
    queue.addProxyDraw(data, requestedMask);
}

Mesh * Model::getMesh(int id)
{
	return m_meshList[id];
}

Mesh* Model::getMesh()
{
	return m_meshList[0];
}

MaterialBinding* Model::getMat(int index) const
{
    return m_materialSlots.at(index);
}

MaterialBinding* Model::getMaterial() const
{
	return m_materialSlots[0];
}

void Model::setMaterial(MaterialInstance* mat)
{
	setSlotMaterial(0, mat);
}

void Model::setSlotMaterial(int index, MaterialBinding* material)
{
    if(!material)
        throw std::invalid_argument("A model material slot requires a material");
    auto& slot = m_materialSlots.at(index);
    if(slot == material)
        return;
    auto* instance = dynamic_cast<MaterialInstance*>(material);
    auto owner = instance ? instance->weak_from_this().lock() : nullptr;
    if(owner)
        m_slotInstances[index] = {std::move(owner), false};
    else
        m_slotInstances.erase(index);
    slot = material;
    m_proxyDirty = true;
}

MaterialInstance* Model::getOrCreateMaterialInstance(int index)
{
    auto* binding = m_materialSlots.at(index);
    const auto existing = m_slotInstances.find(index);
    if(existing != m_slotInstances.end() && existing->second.local)
        return existing->second.instance.get();
    auto* source = dynamic_cast<MaterialInstance*>(binding);
    auto* instance = source ? source->clone() : MaterialInstance::createFromMaterial(binding->getMaterial());
    m_slotInstances[index] = {std::shared_ptr<MaterialInstance>(instance), true};
    m_materialSlots[index] = instance;
    m_proxyDirty = true;
    return instance;
}

void Model::setColor(vec4 color)
{
	m_color = color;
}

std::vector<Mesh*> Model::getMeshList()
{
	return m_meshList;
}

void Model::setMeshList(std::vector<Mesh*> newMeshList)
{
	m_meshList = newMeshList;
    m_proxyDirty = true;
}

int Model::addExtraMeshList(std::vector<Mesh*> newMeshList)
{
	m_extraMeshList.push_back(newMeshList);
	return m_extraMeshList.size() - 1;
}

int Model::getMeshCount()
{
	return m_meshList.size();
}

int Model::getMatCount()
{
	return m_materialSlots.size();
}

int Model::getCurrPose() const
{
	return m_currPose;
}

void Model::setCurrPose(const int currPose)
{
    if (m_currPose == currPose) return;
	m_currPose = currPose;
    m_proxyDirty = true;
}
} // namespace tzw
