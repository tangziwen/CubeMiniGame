#include "ModelLoader.h"
#include "Model.h"
#include "EngineSrc/Technique/Material.h"
#include "EngineSrc/Technique/MaterialPool.h"
#include <filesystem>
#include <stdexcept>
#include <vector>
#include "Utility/file/Tfile.h"
#include "Utility/misc/Tmisc.h"

namespace tzw {
ModelLoader::ModelLoader()
{

}

void ModelLoader::loadModel(Model *model, std::string filePath, bool useCache)
{
    std::lock_guard<std::mutex> lock(m_cacheMutex);
    model->m_proxyDirty = true;
    filePath = std::filesystem::path(filePath).lexically_normal().generic_string();
    const auto modelKey = Material::assetKey(filePath);
    if(useCache)
    {
        const auto cached = m_modelCache.find(modelKey);
        if(cached != m_modelCache.end())
        {
            model->filePath = filePath;
            model->m_meshList = cached->second.meshes;
            model->m_materialSlots = m_slotTables.at(cached->second.slots).bindings;
            model->m_slotInstances.clear();
            return;
        }
    }
	rapidjson::Document doc;
	auto data = Tfile::shared()->getData(Tmisc::getUserPath(filePath),true);
	auto folder = Tfile::shared()->getFolder(filePath);
	doc.Parse<rapidjson::kParseDefaultFlags>(data.getString().c_str());
    if(doc.HasParseError() || !doc.IsObject() || !doc.HasMember("MeshList") || !doc["MeshList"].IsArray())
    {
        throw std::runtime_error("Invalid model JSON or missing MeshList in " + filePath);
    }

    if(!doc.HasMember("MaterialsFileName") || !doc["MaterialsFileName"].IsString() || !doc["MaterialsFileName"].GetStringLength())
    {
        throw std::runtime_error("Expected MaterialsFileName in " + filePath);
    }
    const auto slotsPath = (std::filesystem::path(folder) / doc["MaterialsFileName"].GetString()).lexically_normal().generic_string();
    const auto slotsKey = Material::assetKey(slotsPath);
    auto slots = m_slotTables.find(slotsKey);
    if(slots == m_slotTables.end())
    {
        auto source = Tfile::shared()->getJsonObject(slotsPath);
        if(!source.IsObject() || !source.HasMember("MaterialList") || !source["MaterialList"].IsArray() || source["MaterialList"].Empty())
        {
            throw std::runtime_error("Expected a nonempty MaterialList in " + slotsPath);
        }
        const auto slotsFolder = Tfile::shared()->getFolder(slotsPath);
        ModelMaterialSlots table;
        for(auto& entry : source["MaterialList"].GetArray())
        {
            if(!entry.IsObject() || !entry.HasMember("base") || !entry["base"].IsString() || !entry["base"].GetStringLength())
            {
                throw std::runtime_error("Expected a base material definition for each slot in " + slotsPath);
            }
            if(entry.MemberCount() == 1)
            {
                table.bindings.push_back(Material::getFromFile(entry["base"].GetString(), slotsFolder));
            }
            else
            {
                auto material = std::make_unique<Material>();
                material->loadFromJson(entry, slotsFolder);
                table.bindings.push_back(material.get());
                table.inlineMaterials.push_back(std::move(material));
            }
        }
        slots = m_slotTables.emplace(slotsKey, std::move(table)).first;
    }
    std::vector<Mesh*> meshes;

	//get the Mesh
	auto& meshList = doc["MeshList"];
	for (unsigned int i = 0;i<meshList.Size();i++)
	{
        const auto& meshData = meshList[i];
        if(!meshData.IsObject() || !meshData.HasMember("materialIndex") || !meshData["materialIndex"].IsInt() ||
           meshData["materialIndex"].GetInt() < 0 || static_cast<size_t>(meshData["materialIndex"].GetInt()) >= slots->second.bindings.size())
        {
            throw std::runtime_error("Mesh " + std::to_string(i) + " references an invalid material slot in " + filePath);
        }
		const auto meshName = "model_" + modelKey + "_" + std::to_string(i);
		Mesh * theMesh = MaterialPool::shared()->getMeshByName(meshName);
		if(!theMesh)//mesh use cache
		{
			theMesh = new Mesh();
			//get vertices
			auto &verticesData = meshData["vertices"];
			for(unsigned int k = 0; k < verticesData.Size();k++)
			{
				auto& v = verticesData[k];
				theMesh->addVertex(VertexData(vec3(v[0].GetDouble(),v[1].GetDouble(),v[2].GetDouble()),
						vec3(v[3].GetDouble(),v[4].GetDouble(),v[5].GetDouble()),
						vec2(v[6].GetDouble(),v[7].GetDouble())));
			}
			//get indices
			auto &indicesData = meshData["indices"];
			for(unsigned int k = 0; k < indicesData.Size();k++)
			{
				theMesh->addIndex(indicesData[k].GetInt());
			}
			//material
			theMesh->setMatIndex(meshData["materialIndex"].GetInt());
			//theMesh->caclNormals();
			theMesh->finish(true);
			MaterialPool::shared()->addMesh(meshName, theMesh);
		}
        meshes.push_back(theMesh);
	}
    model->filePath = filePath;
    model->m_materialSlots = slots->second.bindings;
    model->m_slotInstances.clear();
    model->m_meshList = std::move(meshes);
	if(useCache)
	{
		m_modelCache[modelKey] = {model->m_meshList, slotsKey};
	}
}

} // namespace tzw
