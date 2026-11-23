#include "TerrainLodSelector.h"

#include "TerrainMeshCache.h"
#include "TerrainOctree.h"
#include "TerrainSampler.h"

#include <algorithm>

namespace tzw {

TerrainLodDecision TerrainLodSelector::select(const TerrainOctreeNode& node, const TerrainOctreeConfig& config,
	const TerrainLodContext& context) const
{
	if (!config.isValid() || !node.canRender())
	{
		return TerrainLodDecision::DelayLoad;
	}

	if (context.maxViewDistance > 0.0f)
	{
		const AABB worldBounds = node.region().worldAABB(config.mapOffset, config.blockSize);
		const float maxViewDistanceSq = context.maxViewDistance * context.maxViewDistance;
		if (worldBounds.distanceSquaredToPointXZ(context.viewerPosition) > maxViewDistanceSq)
		{
			return TerrainLodDecision::DelayLoad;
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

	int refinedCount = 0;
	bool refined = true;
	while (refined)
	{
		refined = false;
		for (TerrainOctreeNode* node : octree.renderSet().nodes())
		{
			const auto seams = makeTerrainMeshSeams(octree, octree.renderSet(), *node);
			for (const auto& neighbor : seams.neighbors)
			{
				if (neighbor.key.level >= node->key().level)
				{
					continue;
				}
				TerrainMeshCacheEntry& entry = cache.ensure(node->key());
				entry.lastTouchedTimeSeconds = currentTimeSeconds;
				auto found = entry.stitchCompatibility.find(neighbor.key);
				if (found == entry.stitchCompatibility.end())
				{
					const TerrainMeshRequest request = makeTerrainMeshRequest(*node, octree.config(), 0);
					found = entry.stitchCompatibility.emplace(neighbor.key,
						sampler.canStitchNeighbor(map, request, neighbor)).first;
				}
				if (!found->second && octree.refineRenderNode(neighbor.key, context))
				{
					++refinedCount;
					refined = true;
					break;
				}
			}
			if (refined)
			{
				// Refinement replaces the render-set vector; restart neighbor discovery.
				break;
			}
		}
	}
	return refinedCount;
}

} // namespace tzw
