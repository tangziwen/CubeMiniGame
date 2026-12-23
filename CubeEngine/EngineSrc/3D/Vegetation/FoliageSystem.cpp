#include "EngineSrc/3D/Vegetation/FoliageSystem.h"

#include "3D/Model/Model.h"
#include "Rendering/DrawableRenderProxy.h"
#include <cmath>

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

	clusterSize = lod0->m_type == VegetationType::QUAD_TRI ? 8.f : 16.f;
	localBounds.reset();
	billboardSize = vec2(0, 0);
	for (const VegetationBatch* batch : m_lodBatch)
	{
		if (!batch) continue;
		if (batch->m_type == VegetationType::QUAD)
		{
			billboardSize.x = std::max(billboardSize.x, batch->m_info.m_size.x);
			billboardSize.y = std::max(billboardSize.y, batch->m_info.m_size.y);
		}
		else if (batch->m_type == VegetationType::ModelType)
			localBounds.merge(batch->m_model->localAABB());
		else
			localBounds.merge(batch->m_quadMesh->getAabb());
	}
}

Foliage::Foliage(const VegetationInfo& info)
	: m_treeClass(info.vegClassId), m_info(info)
{
}

AABB Foliage::instanceBounds(const Matrix44& transform) const
{
	AABB bounds = m_info.localBounds;
	if (bounds.min().x <= bounds.max().x) bounds.transForm(transform);
	if (m_info.billboardSize.x > 0)
	{
		// ParticleFixedY rotates the quad about world Y, independent of the model rotation.
		vec3 scale;
		transform.getScale(&scale);
		const vec3 origin = transform.getTranslation();
		const float radius = m_info.billboardSize.x * 0.5f * scale.x;
		bounds.update(origin - vec3(radius, 0, radius));
		bounds.update(origin + vec3(radius, m_info.billboardSize.y * scale.y, radius));
	}
	return bounds;
}

void Foliage::addInstance(const InstanceData& instance)
{
	const vec3 origin = instance.transform.getTranslation();
	const Cell cell{static_cast<int>(std::floor(origin.x / m_info.clusterSize)),
		static_cast<int>(std::floor(origin.z / m_info.clusterSize))};
	auto& cluster = m_clusters[cell];
	// Published cells belong to in-flight frames until their last reader releases them.
	if (!cluster) cluster = std::make_shared<FoliageCluster>();
	else if (!cluster.unique()) cluster = std::make_shared<FoliageCluster>(*cluster);
	m_order.push_back({cell, cluster->instances.size()});
	cluster->instanceBounds.push_back(instanceBounds(instance.transform));
	cluster->instances.push_back(instance);
	cluster->bounds.merge(cluster->instanceBounds.back());
	cluster->origins.update(origin);
}

void Foliage::removeInstance(size_t index)
{
	const Location location = m_order.at(index);
	m_order.erase(m_order.begin() + index);
	auto it = m_clusters.find(location.cell);
	auto& cluster = it->second;
	if (cluster->instances.size() == 1)
	{
		m_clusters.erase(it);
		return;
	}
	if (!cluster.unique()) cluster = std::make_shared<FoliageCluster>(*cluster);
	cluster->instances.erase(cluster->instances.begin() + location.slot);
	cluster->instanceBounds.erase(cluster->instanceBounds.begin() + location.slot);
	for (size_t i = index; i < m_order.size(); ++i)
		if (m_order[i].cell == location.cell) --m_order[i].slot;
	cluster->bounds.reset();
	cluster->origins.reset();
	for (size_t i = 0; i < cluster->instances.size(); ++i)
	{
		cluster->bounds.merge(cluster->instanceBounds[i]);
		cluster->origins.update(cluster->instances[i].transform.getTranslation());
	}
}

void Foliage::clearInstances()
{
	m_order.clear();
	m_clusters.clear();
}

const InstanceData& Foliage::instanceAt(size_t index) const
{
	const Location& location = m_order.at(index);
	return m_clusters.at(location.cell)->instances[location.slot];
}

void Foliage::syncClusters(FoliageRenderProxy& proxy) const
{
	proxy.persistent = m_isPersistent;
	proxy.clusters.clear();
	proxy.clusters.reserve(m_clusters.size());
	for (const auto& entry : m_clusters)
		proxy.clusters.push_back(entry.second);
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
            if (!group->instanceCount()) continue;
            auto& proxy = frame.foliage.emplace_back();
            group->syncClusters(proxy);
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
