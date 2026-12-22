#include "SpriteInstanceMgr.h"
#include <algorithm>
#include "Rendering/DrawableRenderProxy.h"
#include "Technique/MaterialPool.h"
namespace tzw {
	SpriteInstanceMgr::SpriteInstanceMgr()
	{
		setIsAccpectOcTtree(false);
		initMesh();
	}
	int SpriteInstanceMgr::addTileType(std::string filePath)
	{
		auto iter = m_tileTypeIdMap.find(filePath);
		if(iter == m_tileTypeIdMap.end())
		{
			m_totalTypes ++;//inc for type id

			auto material = new MaterialInstance();
			material->loadFromMaterial("SpriteInstance2D");
			auto texture = TextureMgr::shared()->getByPath(filePath);
			material->setTex("SpriteTexture", texture);

			



			SpriteTypeInfo * tileType = new SpriteTypeInfo();
			tileType->material = material;
			m_tileTypeIdMap[filePath] = m_totalTypes;
			m_tileTypePool[m_totalTypes] = tileType;
			return m_totalTypes;
		}
		else
		{
			return m_tileTypeIdMap[filePath];
		}
		
	}

	void SpriteInstanceMgr::initMap(int w, int h)
	{

	}

	SpriteInstanceInfo * SpriteInstanceMgr::addTile(SpriteInstanceInfo * info)
	{
		m_tilesList.emplace_back(info);
		return info;
	}

	void SpriteInstanceMgr::setOverLay(SpriteInstanceInfo *info, vec4 color)
	{
		info->overLayColor = color;
	}

	void SpriteInstanceMgr::removeTileAt(unsigned short x, unsigned short y)
	{
	}
	void SpriteInstanceMgr::removeSprite(SpriteInstanceInfo* info)
	{
		auto iter = std::find(m_tilesList.begin(), m_tilesList.end(), info);
		if(iter != m_tilesList.end())
		{
			m_tilesList.erase(iter);
		}
		else
		{
			printf("????");
		}
	}
	void SpriteInstanceMgr::initMesh()
	{
		m_mesh = new tzw::Mesh();
		m_mesh->addIndex(0);
		m_mesh->addIndex(1);
		m_mesh->addIndex(2);
		m_mesh->addIndex(0);
		m_mesh->addIndex(2);
		m_mesh->addIndex(3);

		vec2 lb(0, 0);
		vec2 rt(1,1);
		vec2 size(32.f, 32.f);
		auto width = size.x;
		auto height = size.y;
		float halfwidth = width / 2.0f;
		float halfHeight = height / 2.0f;
		m_mesh->clearVertices();
		auto vertex_0 = VertexData(vec3(-halfwidth,-halfHeight,-1),vec2(lb.x,lb.y));
		m_mesh->addVertex(vertex_0);// left bottom
		auto  vertex_1 = VertexData(vec3(halfwidth,-halfHeight,-1),vec2(rt.x,lb.y));
		m_mesh->addVertex(vertex_1);// right bottom
		auto  vertex_2 = VertexData(vec3(halfwidth,halfHeight,-1),vec2(rt.x,rt.y));
		m_mesh->addVertex(vertex_2); // right top
		auto vertex_3 = VertexData(vec3(-halfwidth,halfHeight,-1),vec2(lb.x,rt.y));
		m_mesh->addVertex(vertex_3); // left top
		m_mesh->finish(true);
	}

    void SpriteInstanceMgr::syncRenderProxy(DrawableFrame& frame)
    {
        if (!m_mesh || m_tilesList.empty()) return;
        std::array<std::unordered_map<int, std::vector<InstanceData>>, SpriteInstanceTotalLayer> layers;
        for (const SpriteInstanceInfo* tile : m_tilesList)
        {
            if (!tile->m_isVisible || tile->layer >= layers.size()) continue;
            auto& instance = layers[tile->layer][tile->type].emplace_back();
            instance.transform.setTranslate(vec3(tile->pos.x, tile->pos.y, 0.f));
            instance.transform.setScale(vec3(tile->scale.x, tile->scale.y, 1.f));
            instance.extraInfo = tile->overLayColor;
            instance.extraInfo2 = vec4(tile->alpha, 0.f, 0.f, 0.f);
        }
        for (auto& layer : layers)
        {
            for (const auto& pair : m_tileTypePool)
            {
                auto& instances = layer[pair.first];
                if (instances.empty()) continue;
                auto& proxy = frame.gui.emplace_back();
                proxy.mesh = m_mesh;
                proxy.material = pair.second->material;
                proxy.world = getTransform();
                proxy.instances.swap(instances);
            }
        }
    }

	int SpriteInstanceMgr::getOrAddType(const std::string& filePath)
	{
		auto iter = m_tileTypeIdMap.find(filePath);
		if(iter != m_tileTypeIdMap.end())
		{
			return iter->second;
		}
		else
		{
			return addTileType(filePath);
		}
		return -1;
	}

} // namespace tzw
