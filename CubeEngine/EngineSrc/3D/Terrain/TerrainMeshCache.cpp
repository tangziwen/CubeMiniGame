#include "TerrainMeshCache.h"
#include "GameMapConfig.h"

#include <algorithm>

namespace tzw {

TerrainMeshCacheEntry* TerrainMeshCache::find(const TerrainNodeKey& key)
{
	auto result = m_entries.find(key);
	return result == m_entries.end() ? nullptr : &result->second;
}

const TerrainMeshCacheEntry* TerrainMeshCache::find(const TerrainNodeKey& key) const
{
	auto result = m_entries.find(key);
	return result == m_entries.end() ? nullptr : &result->second;
}

TerrainMeshCacheEntry& TerrainMeshCache::ensure(const TerrainNodeKey& key)
{
	return m_entries[key];
}

TerrainMeshRequest TerrainMeshCache::makeRequest(const TerrainOctreeNode& node,
	const TerrainOctreeConfig& config)
{
	return makeRequest(node, config, TerrainMeshSeamSet());
}

TerrainMeshRequest TerrainMeshCache::makeRequest(const TerrainOctreeNode& node,
	const TerrainOctreeConfig& config, const TerrainMeshSeamSet& seams)
{
	TerrainMeshCacheEntry& entry = ensure(node.key());
	return makeTerrainMeshRequest(node, config, entry.revision + 1, seams);
}

bool TerrainMeshCache::hasFreshReadyMesh(const TerrainNodeKey& key,
	const TerrainMeshSeamSet& seams) const
{
	const TerrainMeshCacheEntry* entry = find(key);
	return entry && entry->state == TerrainMeshState::Ready
		&& entry->request.seams == seams;
}

bool TerrainMeshCache::hasMatchingRequest(const TerrainNodeKey& key,
	const TerrainMeshSeamSet& seams) const
{
	const TerrainMeshCacheEntry* entry = find(key);
	return entry && entry->request.seams == seams;
}

void TerrainMeshCache::markRequested(const TerrainMeshRequest& request)
{
	TerrainMeshCacheEntry& entry = ensure(request.key);
	entry.state = TerrainMeshState::Requested;
	entry.request = request;
	entry.revision = request.revision;
	entry.pendingMesh.reset();
	entry.pendingRevision = 0;
}

bool TerrainMeshCache::storeReady(const TerrainMeshRequest& request, std::unique_ptr<Mesh> mesh)
{
	TerrainMeshCacheEntry* entry = find(request.key);
	if (!entry || entry->revision != request.revision)
	{
		return false;
	}

	entry->state = TerrainMeshState::Ready;
	entry->request = request;
	entry->mesh = std::move(mesh);
	entry->pendingMesh.reset();
	entry->pendingRevision = 0;
	entry->meshRevision = request.revision;
	return true;
}

bool TerrainMeshCache::storePending(const TerrainMeshRequest& request, std::unique_ptr<Mesh> mesh)
{
	TerrainMeshCacheEntry* entry = find(request.key);
	if (!entry || entry->revision != request.revision || !mesh)
	{
		return false;
	}
	entry->state = TerrainMeshState::Ready;
	entry->request = request;
	entry->pendingMesh = std::move(mesh);
	entry->pendingRevision = request.revision;
	return true;
}

bool TerrainMeshCache::commitReadyMeshes(const TerrainRenderSet& renderSet)
{
	// Validate the entire cut before replacing any mesh still used by a drawable.
	for (TerrainOctreeNode* node : renderSet.nodes())
	{
		const TerrainMeshCacheEntry* entry = find(node->key());
		if (!entry || entry->state != TerrainMeshState::Ready
			|| entry->request.revision != entry->revision
			|| !((entry->pendingMesh && entry->pendingRevision == entry->revision)
				|| (entry->mesh && entry->meshRevision == entry->revision)))
		{
			return false;
		}
	}
	for (TerrainOctreeNode* node : renderSet.nodes())
	{
		TerrainMeshCacheEntry* entry = find(node->key());
		if (entry->pendingMesh)
		{
			// Drawable removal still consults the old mesh, including when its
			// replacement is empty. Keep it alive until drawable synchronization.
			if (entry->mesh)
			{
				m_retiredMeshes.push_back(std::move(entry->mesh));
			}
			entry->mesh = std::move(entry->pendingMesh);
			entry->meshRevision = entry->pendingRevision;
			entry->pendingRevision = 0;
		}
	}
	return true;
}

void TerrainMeshCache::releaseRetiredMeshes()
{
	m_retiredMeshes.clear();
}

bool TerrainMeshCache::markFailed(const TerrainMeshRequest& request)
{
	TerrainMeshCacheEntry* entry = find(request.key);
	if (!entry || entry->revision != request.revision)
	{
		return false;
	}

	entry->state = TerrainMeshState::Empty;
	entry->request = request;
	return true;
}

void TerrainMeshCache::invalidate(const TerrainNodeKey& key)
{
	++m_invalidationVersion;
	TerrainMeshCacheEntry& entry = ensure(key);
	entry.state = TerrainMeshState::Empty;
	entry.pendingMesh.reset();
	entry.pendingRevision = 0;
	entry.stitchCompatibility.clear();
	++entry.revision;
	entry.request.revision = entry.revision;
}

void TerrainMeshCache::invalidateInBounds(const TerrainEditBounds& bounds, const TerrainOctreeConfig& config)
{
	++m_invalidationVersion;
	if (!config.isValid())
	{
		return;
	}
	for (auto& pair : m_entries)
	{
		const TerrainNodeKey& key = pair.first;
		TerrainMeshCacheEntry& entry = pair.second;
		if (entry.state == TerrainMeshState::Empty && entry.stitchCompatibility.empty())
		{
			continue;
		}

		const TerrainRegion region = config.regionForKey(key);
		const int stride = region.sampleStride(config.meshCellCount);
		const int s = std::max(stride, 1);
		const TerrainInt3 cellMax = region.cellMaxExclusive();
		// Stitching reads coarse corners two strides away, including the positive endpoint.
		const TerrainInt3 paddedMin(
			region.voxelMin.x - 2 * s,
			region.voxelMin.y - 2 * s,
			region.voxelMin.z - 2 * s);
		const TerrainInt3 paddedMax(
			cellMax.x + 2 * s + 1,
			cellMax.y + 2 * s + 1,
			cellMax.z + 2 * s + 1);

		if (bounds.voxelMaxExclusive.x <= paddedMin.x || bounds.voxelMin.x >= paddedMax.x
			|| bounds.voxelMaxExclusive.y <= paddedMin.y || bounds.voxelMin.y >= paddedMax.y
			|| bounds.voxelMaxExclusive.z <= paddedMin.z || bounds.voxelMin.z >= paddedMax.z)
		{
			continue;
		}

		entry.state = TerrainMeshState::Empty;
		entry.pendingMesh.reset();
		entry.pendingRevision = 0;
		entry.stitchCompatibility.clear();
		++entry.revision;
		entry.request.revision = entry.revision;
	}
}

void TerrainMeshCache::touchRenderSet(const TerrainRenderSet& renderSet, float currentTimeSeconds)
{
	for (TerrainOctreeNode* node : renderSet.nodes())
	{
		if (!node)
		{
			continue;
		}
		ensure(node->key()).lastTouchedTimeSeconds = currentTimeSeconds;
	}
}

int TerrainMeshCache::finishReadyMeshesForRender(const TerrainRenderSet& renderSet)
{
	int finishedCount = 0;
	for (TerrainOctreeNode* node : renderSet.nodes())
	{
		if (!node)
		{
			continue;
		}

		TerrainMeshCacheEntry* entry = find(node->key());
		if (!entry || entry->state != TerrainMeshState::Ready || !entry->mesh || entry->mesh->isEmpty())
		{
			continue;
		}

		RenderBuffer* indexBuffer = entry->mesh->getIndexBuf();
		RenderBuffer* arrayBuffer = entry->mesh->getArrayBuf();
		if (indexBuffer && indexBuffer->bufferId() && arrayBuffer && arrayBuffer->bufferId())
		{
			continue;
		}

		entry->mesh->finish();
		++finishedCount;
	}
	return finishedCount;
}

void TerrainMeshCache::evictUnused(const TerrainRenderSet& renderSet, const TerrainOctreeConfig& config,
	const vec3& viewerPosition, float currentTimeSeconds,
	float unloadDistance, float keepAliveSeconds)
{
	if (!config.isValid() || unloadDistance <= 0.0f)
	{
		return;
	}

	const float unloadDistanceSq = unloadDistance * unloadDistance;
	for (auto iter = m_entries.begin(); iter != m_entries.end();)
	{
		const TerrainNodeKey& key = iter->first;
		const TerrainMeshCacheEntry& entry = iter->second;
		const TerrainRegion region = config.regionForKey(key);
		const AABB worldBounds = region.worldAABB(config.mapOffset, config.blockSize);
		const bool canEvict = entry.state != TerrainMeshState::Requested
			&& !renderSet.contains(key)
			&& entry.lastTouchedTimeSeconds >= 0.0f
			&& currentTimeSeconds - entry.lastTouchedTimeSeconds > keepAliveSeconds
			&& worldBounds.distanceSquaredToPointXZ(viewerPosition) > unloadDistanceSq;
		if (canEvict)
		{
			iter = m_entries.erase(iter);
		}
		else
		{
			++iter;
		}
	}
}

void TerrainMeshCache::clear()
{
	++m_invalidationVersion;
	m_entries.clear();
	m_retiredMeshes.clear();
}

size_t TerrainMeshCache::size() const
{
	return m_entries.size();
}

} // namespace tzw
