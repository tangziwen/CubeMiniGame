#pragma once

#include "TerrainMeshRequest.h"
#include "TerrainOctreeNode.h"
#include "TerrainRenderSet.h"
#include "../../Mesh/Mesh.h"

#include <memory>
#include <unordered_map>

namespace tzw {

struct TerrainMeshCacheEntry
{
	TerrainMeshState state = TerrainMeshState::Empty;
	TerrainMeshRequest request;
	std::unique_ptr<Mesh> mesh;
	std::unique_ptr<Mesh> pendingMesh;
	int pendingRevision = 0;
	float lastTouchedTimeSeconds = -1.0f;
	int revision = 0;
	int meshRevision = 0;
	std::unordered_map<TerrainNodeKey, bool> stitchCompatibility;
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
	void releaseRetiredMeshes();
	bool markFailed(const TerrainMeshRequest& request);
	void invalidate(const TerrainNodeKey& key);
	void invalidateInBounds(const TerrainEditBounds& bounds, const TerrainOctreeConfig& config);
	void touchRenderSet(const TerrainRenderSet& renderSet, float currentTimeSeconds);
	int finishReadyMeshesForRender(const TerrainRenderSet& renderSet);
	void evictUnused(const TerrainRenderSet& renderSet, const TerrainOctreeConfig& config,
		const vec3& viewerPosition, float currentTimeSeconds,
		float unloadDistance, float keepAliveSeconds);
	void clear();
	size_t size() const;
	uint64_t invalidationVersion() const { return m_invalidationVersion; }

private:
	std::unordered_map<TerrainNodeKey, TerrainMeshCacheEntry> m_entries;
	std::vector<std::unique_ptr<Mesh>> m_retiredMeshes;
	uint64_t m_invalidationVersion = 0;
};

} // namespace tzw
