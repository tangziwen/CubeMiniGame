#include "Model.h"
#include <stdexcept>

#include "ModelLoader.h"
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
	if(getIsVisible())
	{
		if(m_currPose == -1)
		{
		    for(auto mesh : m_meshList)
		    {
				auto mat = getMat(mesh->getMatIndex());
				const DrawPassTypeMask drawPass = getDrawPassForRequest(mat, drawPassMask);
				if(drawPass == DrawPassType::Unset)
				{
					continue;
				}
		        RenderCommand command(mesh,mat, this, drawPass);
    			setUpCommand(command);
		        setUpTransFormation(command.m_transInfo);
		        queues->addRenderCommand(command, requirementArg);
		    }
		}else
		{
		    for(auto mesh : m_extraMeshList[m_currPose])
		    {
		        auto tech = getMat(mesh->getMatIndex());
				const DrawPassTypeMask drawPass = getDrawPassForRequest(tech, drawPassMask);
				if(drawPass == DrawPassType::Unset)
				{
					continue;
				}
		        RenderCommand command(mesh,tech, this, drawPass);
    			setUpCommand(command);
		        setUpTransFormation(command.m_transInfo);
		        queues->addRenderCommand(command, requirementArg);
		    }
		}

    }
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
	m_currPose = currPose;
}
} // namespace tzw
