#pragma once
#include <map>
#include <memory>
#include <utility>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include "Mesh/InstanceData.h"

#include "../../Mesh/Mesh.h"
#include "EngineSrc/Interface/Drawable3D.h"
#include "EngineSrc/Texture/TextureMgr.h"
namespace tzw {
	class Model;
	class FoliageSystem;
	struct FoliageCluster;
	struct FoliageRenderProxy;
    enum class VegetationType
    {
	    QUAD_TRI,
    	ModelType,
    	QUAD,
    };
	struct VegetationBatInfo
	{
		VegetationBatInfo();
		VegetationBatInfo(VegetationType theType, std::string filePath, vec2 size = vec2(0.8, 0.8));
		VegetationType m_type;
		std::string file_path;
		vec2 m_size;
	};
	struct VegetationBatch
	{
		VegetationBatch(const VegetationBatInfo * info);
		Model * m_model = nullptr;
		Mesh * m_quadMesh = nullptr;
		MaterialInstance * m_quadMat = nullptr;
		VegetationType m_type;
		VegetationBatInfo m_info;
	};
	struct VegetationInfo
	{
		VegetationInfo(std::string name);
		void init(const VegetationBatInfo * lod0, const VegetationBatInfo * lod1, const VegetationBatInfo * lod2);
		VegetationBatch * m_lodBatch[3]{};
		AABB localBounds;
		vec2 billboardSize = vec2(0, 0);
		float clusterSize = 16.f;
		std::string m_name;
		int vegClassId = -1;
	};

	class Foliage
	{
	public:
		explicit Foliage(const VegetationInfo& info);
		void addInstance(const InstanceData& instance);
		void removeInstance(size_t index);
		void clearInstances();
		size_t instanceCount() const { return m_order.size(); }
		const InstanceData& instanceAt(size_t index) const;
		void syncClusters(FoliageRenderProxy& proxy) const;
		const int m_treeClass;
		bool m_isPersistent = false;
	private:
		using Cell = std::pair<int, int>;
		struct Location
		{
			Cell cell;
			size_t slot;
		};
		AABB instanceBounds(const Matrix44& transform) const;
		const VegetationInfo& m_info;
		std::map<Cell, std::shared_ptr<FoliageCluster>> m_clusters;
		std::vector<Location> m_order;
	};

	class FoliageSystem : public Singleton<FoliageSystem>, public Drawable3D
	{
	public:
	  int regVegetation(VegetationInfo * vegeInfo);
	  void addTreeGroup(Foliage* treeGroup);
	  void removeFoliage(Foliage * foliage);
      FoliageSystem();
      void syncRenderProxy(DrawableFrame& frame) override;
	  VegetationInfo* getVegetationInfoByName(std::string name);
	  const VegetationInfo& getVegetationInfo(int id) const { return *m_infoList.at(id); }
	private:
		std::unordered_map<int, std::unordered_set<Foliage*>> m_tree;
		std::vector<VegetationInfo *> m_infoList;
	};

} // namespace tzw
