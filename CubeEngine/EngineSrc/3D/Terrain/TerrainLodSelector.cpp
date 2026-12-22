#include "TerrainLodSelector.h"

#include "TerrainMeshCache.h"
#include "TerrainOctree.h"
#include "TerrainSampler.h"

#include <algorithm>

namespace tzw {

TerrainLodDecision TerrainLodSelector::select(const TerrainOctreeNode& node, const TerrainOctreeConfig& config,
	const TerrainLodContext& context) const
{
	const vec3i& min = node.region().voxelMin;
	if (!config.isValid() || !node.canRender()
		|| min.x >= config.domainSize.x || min.y >= config.domainSize.y || min.z >= config.domainSize.z)
	{
		return TerrainLodDecision::DelayLoad;
	}

	if (context.maxViewDistance > 0.0f)
	{
		const AABB worldBounds = node.region().worldAABB(config.mapOffset, config.blockSize);
		const float maxViewDistanceSq = context.maxViewDistance * context.maxViewDistance;
		if (worldBounds.distanceSquaredToPointXZ(context.viewerPosition) > maxViewDistanceSq)
		{
			return context.keepDistantTerrain ? TerrainLodDecision::RenderSelf : TerrainLodDecision::DelayLoad;
		}
	}

	const int maxDepth = context.maxDepthOverride >= 0
		? std::min(context.maxDepthOverride, config.maxDepth)
		: config.maxDepth;
	if (context.forceLeaf && node.key().level < maxDepth)
	{
		return TerrainLodDecision::Subdivide;
	}
	if (node.key().level >= maxDepth || !node.canSubdivide(config))
	{
		return TerrainLodDecision::RenderSelf;
	}

	const vec3 center = node.region().worldCenter(config.mapOffset, config.blockSize);
	const float distance = center.distance(context.viewerPosition);
	const float splitDistance = static_cast<float>(node.region().cellSize) * config.blockSize * context.splitDistanceScale;
	return distance < splitDistance ? TerrainLodDecision::Subdivide : TerrainLodDecision::RenderSelf;
}

int TerrainLodSelector::updateCompatibleRenderSet(TerrainOctree& octree, TerrainMeshCache& cache,
	const TerrainSampler& sampler, GameMap* map, const TerrainLodContext& context,
	float currentTimeSeconds) const
{
	if (!map || !octree.isValid())
	{
		return 0;
	}

	cache.beginStitchPlan();
	int refinedCount = 0;
	// A refinement appends its children and any balancing splits to this work list.
	TerrainRenderSet::NodeList pending = octree.renderSet().nodes();
	for (size_t i = 0; i < pending.size(); ++i)
	{
		TerrainOctreeNode* node = pending[i];
		const TerrainNodeKey key = node->key();
		if (key.level < 2 || !octree.renderSet().contains(key)) continue;
		for (int mask = 1; mask < 8; ++mask)
		{
			TerrainNodeKey adjacent = key.parent();
			if (mask & 1) adjacent.x += (key.x & 1) ? 1 : -1;
			if (mask & 2) adjacent.y += (key.y & 1) ? 1 : -1;
			if (mask & 4) adjacent.z += (key.z & 1) ? 1 : -1;
			const TerrainOctreeNode* coarse = octree.renderSet().findNode(adjacent);
			if (!coarse) continue;
			const TerrainMeshNeighbor neighbor{adjacent, coarse->region(),
				coarse->region().sampleStride(octree.config().meshCellCount)};
			if (!cache.canStitch(*node, neighbor, octree.config(), sampler, map, currentTimeSeconds)
				&& octree.refineRenderNode(adjacent, context, &pending))
			{
				++refinedCount;
			}
		}
	}
	return refinedCount;
}

} // namespace tzw
