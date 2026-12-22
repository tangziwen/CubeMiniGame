#include "EngineSrc/3D/Vegetation/FoliageSystem.h"

#include "3D/Model/Model.h"
#include "Rendering/DrawableRenderProxy.h"

namespace tzw {
VegetationBatInfo::VegetationBatInfo()
{
}

VegetationBatInfo::VegetationBatInfo(VegetationType theType, std::string filePath, vec2 size)
{
	m_type = theType;
	file_path = filePath;
	m_size = size;
}

VegetationBatch::VegetationBatch(const VegetationBatInfo * info)
{
	m_type = info->m_type;
	auto filePath = info->file_path;
	m_info = (*info);
	
	switch (m_type)
	{
	case VegetationType::QUAD_TRI:
		{
			auto theMesh = new Mesh();
			float halfWidth = m_info.m_size.x / 2.f;
			float halfHeight = m_info.m_size.y / 2.f;
			VertexData vertices[] = {
				//#1
				VertexData(vec3(-1.0f *halfWidth, -1.0f * halfHeight, -0.5f), vec2(0.0f, 0.0f)), 
				VertexData(vec3( 1.0f *halfWidth, -1.0f * halfHeight,  -0.5f), vec2(1.0f, 0.0f)),
				VertexData(vec3(1.0f *halfWidth,  1.0f * halfHeight,  -0.5f), vec2(1.0f, 1.0f)), 
				VertexData(vec3( -1.0f *halfWidth,  1.0f * halfHeight,  -0.5f), vec2(0.0f, 1.0f)),

				//#2
				VertexData(vec3(-0.707f *halfWidth - 0.353, -1.0f * halfHeight, -0.707f *halfWidth + 0.353), vec2(0.0f, 0.0f)),
				VertexData(vec3(0.707f *halfWidth - 0.353, 1.0f * halfHeight,  0.707f * halfWidth + 0.353), vec2(1.0f, 1.0f)),
				VertexData(vec3(-0.707f *halfWidth - 0.353,  1.0f * halfHeight,  -0.707f * halfWidth + 0.353), vec2(0.0f, 1.0f)),
				VertexData(vec3(0.707f *halfWidth - 0.353,  -1.0f * halfHeight,  0.707f * halfWidth + 0.353), vec2(1.0f, 0.0f)),

				//#3
				VertexData(vec3(-0.707f *halfWidth + 0.353, -1.0f * halfHeight, 0.707f *halfWidth + 0.353), vec2(0.0f, 0.0f)),
				VertexData(vec3(0.707f *halfWidth + 0.353, 1.0f * halfHeight,  -0.707f * halfWidth + 0.353), vec2(1.0f, 1.0f)),
				VertexData(vec3(-0.707f *halfWidth + 0.353,  1.0f * halfHeight,  0.707f * halfWidth + 0.353), vec2(0.0f, 1.0f)),
				VertexData(vec3(0.707f *halfWidth + 0.353,  -1.0f * halfHeight,  -0.707f * halfWidth + 0.353), vec2(1.0f, 0.0f)),

			};

			unsigned short indices[] = {
				0, 1, 2, 0, 2, 3,     4, 5, 6, 4, 7, 5,   8, 9, 10, 8, 11, 9,
			};
			theMesh->addVertices(vertices,sizeof(vertices)/sizeof(VertexData));
			theMesh->addIndices(indices,sizeof(indices)/sizeof(unsigned short));
			theMesh->finish();
			m_quadMesh = theMesh;
			m_quadMat = MaterialInstance::createFromMaterial("Grass");
			auto tex = TextureMgr::shared()->getByPath(filePath);
			 
			tex->genMipMap();
			tex->setWarp(RenderFlag::WarpAddress::ClampToEdge);
			m_quadMat->setTex("DiffuseMap", tex);
		}
		break;
		case VegetationType::QUAD:
		{
			auto theMesh = new Mesh();
			float halfWidth = m_info.m_size.x / 2.f;
			float halfHeight = m_info.m_size.y / 2.f;
			VertexData vertices[] = {
				//#1
				VertexData(vec3(-1.0f *halfWidth, 0, -0.5f), vec2(0.0f, 0.0f)), 
				VertexData(vec3( 1.0f *halfWidth, 0,  -0.5f), vec2(1.0f, 0.0f)),
				VertexData(vec3(1.0f *halfWidth,  2.0f * halfHeight,  -0.5f), vec2(1.0f, 1.0f)), 
				VertexData(vec3( -1.0f *halfWidth,  2.0f * halfHeight,  -0.5f), vec2(0.0f, 1.0f)),
			};

			unsigned short indices[] = {
				0, 1, 2, 0, 2, 3,
			};
			theMesh->addVertices(vertices,sizeof(vertices)/sizeof(VertexData));
			theMesh->addIndices(indices,sizeof(indices)/sizeof(unsigned short));
			theMesh->finish();
			m_quadMesh = theMesh;
			m_quadMat = MaterialInstance::createFromMaterial("BillBoardInstance");
			auto tex = TextureMgr::shared()->getByPath(filePath);
			 
			tex->genMipMap();
			tex->setWarp(RenderFlag::WarpAddress::ClampToEdge);
			m_quadMat->setTex("DiffuseMap", tex);
		}
		break;
	case VegetationType::ModelType:
		{
			auto treeModel = Model::create(filePath, false);
			m_model = treeModel;
			for(auto i = 0; i < treeModel->getMatCount(); i ++)
			{
				auto mat = treeModel->getOrCreateMaterialInstance(i);
				mat->ensureUniqueMaterial()->setIsEnableInstanced(true);
				mat->reload();
			}
		}
		break;
	default: ;
	}
}

VegetationInfo::VegetationInfo(std::string name):
	m_name(name)
{
}

void VegetationInfo::init(const VegetationBatInfo * lod0, const VegetationBatInfo * lod1, const VegetationBatInfo * lod2)
{
	m_lodBatch[0] = new VegetationBatch(lod0);
	if(lod1)
	{
		m_lodBatch[1] = new VegetationBatch(lod1);
	} else
	{
		m_lodBatch[1] = nullptr;
	}
	
	if(lod2)
	{
		m_lodBatch[2] = new VegetationBatch(lod2);
	} else
	{
		m_lodBatch[2] = nullptr;
	}
	
}

Foliage::Foliage(int treeClass)
{
	m_treeClass = treeClass;
}

FoliageSystem::FoliageSystem()
{
    setCastShadow(true);
}

int FoliageSystem::regVegetation(VegetationInfo * vegeInfo)
{
	m_infoList.push_back(vegeInfo);
	int id = m_infoList.size() -1;
	vegeInfo->vegClassId = id;
	return id;
}

void FoliageSystem::addTreeGroup(Foliage* treeGroup)
{
	m_tree[treeGroup->m_treeClass].insert(treeGroup);
}

void FoliageSystem::removeFoliage(Foliage* foliage)
{
	m_tree[foliage->m_treeClass].erase(foliage);
	delete foliage;
}

VegetationInfo* FoliageSystem::getVegetationInfoByName(std::string name)
{
	for(auto info :m_infoList)
	{
		if(info->m_name == name)
		{
			return info;
		}
	}
	return nullptr;
}

void FoliageSystem::syncRenderProxy(DrawableFrame& frame)
{
    for (const auto& pair : m_tree)
    {
        const auto* info = m_infoList.at(pair.first);
        for (const Foliage* group : pair.second)
        {
            if (group->m_instance.empty()) continue;
            auto& proxy = frame.foliage.emplace_back();
            proxy.instances = group->m_instance;
            proxy.persistent = group->m_isPersistent;
            for (int i = 0; i < 3; ++i)
            {
                const VegetationBatch* batch = info->m_lodBatch[i];
                if (!batch) continue;
                auto& lod = proxy.lods[i];
                if (batch->m_type == VegetationType::ModelType)
                {
                    lod.castShadow = isCastShadow() && i < 2;
                    Model* model = batch->m_model;
                    for (int j = 0; j < model->getMeshCount(); ++j)
                    {
                        Mesh* mesh = model->getMesh(j);
                        auto* material = model->getOrCreateMaterialInstance(mesh->getMatIndex());
                        lod.sections.push_back({mesh, material, material->weak_from_this().lock(), nullptr});
                    }
                }
                else
                {
                    lod.sections.push_back({batch->m_quadMesh, batch->m_quadMat, nullptr, nullptr});
                }
            }
        }
    }
}

} // namespace tzw
