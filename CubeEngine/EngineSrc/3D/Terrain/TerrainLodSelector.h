#pragma once

#include "TerrainOctreeNode.h"

namespace tzw {

class TerrainOctree;
class TerrainMeshCache;
class TerrainSampler;
class GameMap;

enum class TerrainLodDecision
{
	RenderSelf,
	Subdivide,
	KeepParentFallback,
	DelayLoad,
};

struct TerrainLodContext
{
	vec3 viewerPosition;
	float splitDistanceScale = 2.5f;
	float maxViewDistance = -1.0f;
	int maxDepthOverride = -1;
	bool forceLeaf = false;
	bool keepDistantTerrain = false;
};

class TerrainLodSelector
{
public:
	TerrainLodDecision select(const TerrainOctreeNode& node, const TerrainOctreeConfig& config,
		const TerrainLodContext& context) const;
	int updateCompatibleRenderSet(TerrainOctree& octree, TerrainMeshCache& cache,
		const TerrainSampler& sampler, GameMap* map, const TerrainLodContext& context,
		float currentTimeSeconds = 0.0f) const;
};

} // namespace tzw
