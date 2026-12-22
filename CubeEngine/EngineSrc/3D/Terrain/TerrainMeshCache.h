#pragma once

#include "TerrainMeshRequest.h"
#include "TerrainOctreeNode.h"
#include "TerrainRenderSet.h"
#include "../../Mesh/Mesh.h"

#include <memory>
#include <unordered_map>

namespace tzw {

class GameMap;
class TerrainOctree;
class TerrainSampler;

struct TerrainStitchCompatibility
{
	bool compatible = false;
	uint64_t plan = 0;
};

struct TerrainMeshCacheEntry
{
	TerrainMeshState state = TerrainMeshState::Empty;
	TerrainMeshRequest request;
	// Published meshes can outlive their cache slot while a render proxy uses them.
	std::shared_ptr<Mesh> mesh;
	std::unique_ptr<Mesh> pendingMesh;
	int pendingRevision = 0;
	float lastTouchedTimeSeconds = -1.0f;
	int revision = 0;
	int meshRevision = 0;
	std::unordered_map<TerrainNodeKey, TerrainStitchCompatibility> stitchCompatibility;
};

class TerrainMeshCache
{
public:
	TerrainMeshCacheEntry* find(const TerrainNodeKey& key);
	const TerrainMeshCacheEntry* find(const TerrainNodeKey& key) const;
	TerrainMeshCacheEntry& ensure(const TerrainNodeKey& key);

	TerrainMeshRequest makeRequest(const TerrainOctreeNode& node, const TerrainOctreeConfig& config);
	TerrainMeshRequest makeRequest(const TerrainOctreeNode& node, const TerrainOctreeConfig& config,
		const TerrainMeshSeamSet& seams);
	bool hasFreshReadyMesh(const TerrainNodeKey& key, const TerrainMeshSeamSet& seams) const;
	bool hasMatchingRequest(const TerrainNodeKey& key, const TerrainMeshSeamSet& seams) const;
	void markRequested(const TerrainMeshRequest& request);
	bool storeReady(const TerrainMeshRequest& request, std::unique_ptr<Mesh> mesh);
	bool storePending(const TerrainMeshRequest& request, std::unique_ptr<Mesh> mesh);
	bool commitReadyMeshes(const TerrainRenderSet& renderSet);
	bool publishReadyMeshes(const TerrainRenderSet& target, const std::vector<TerrainMeshSeamSet>& seams,
		TerrainRenderSet& active);
	void releaseRetiredMeshes();
	bool markFailed(const TerrainMeshRequest& request);
	void invalidate(const TerrainNodeKey& key);
	void invalidateInBounds(const TerrainEditBounds& bounds, const TerrainOctreeConfig& config, bool densityChanged = true);
	void beginStitchPlan();
	bool canStitch(const TerrainOctreeNode& fine, const TerrainMeshNeighbor& coarse, const TerrainOctreeConfig& config,
		const TerrainSampler& sampler, GameMap* map, float currentTimeSeconds);
	bool stitchRequirementsChanged(const TerrainOctree& octree, const TerrainSampler& sampler,
		GameMap* map, float currentTimeSeconds);
	void touchRenderSet(const TerrainRenderSet& renderSet, float currentTimeSeconds);
	uint64_t invalidationRevision() const { return m_invalidationRevision; }
	void evictUnused(const TerrainRenderSet& renderSet, const TerrainOctreeConfig& config,
		const vec3& viewerPosition, float currentTimeSeconds,
		float unloadDistance, float keepAliveSeconds);
	void clear();
	size_t size() const;

private:
	std::unordered_map<TerrainNodeKey, TerrainMeshCacheEntry> m_entries;
	std::vector<std::shared_ptr<Mesh>> m_retiredMeshes;
	struct InvalidatedStitch
	{
		TerrainNodeKey fine;
		TerrainNodeKey coarse;
		bool wasCompatible;
	};
	std::vector<InvalidatedStitch> m_invalidatedStitches;
	uint64_t m_stitchPlan = 0;
	uint64_t m_invalidationRevision = 0;
};

} // namespace tzw
