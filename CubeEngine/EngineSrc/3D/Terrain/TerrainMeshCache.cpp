#include "TerrainMeshCache.h"
#include "GameMapConfig.h"
#include "TerrainOctree.h"
#include "TerrainSampler.h"

#include <algorithm>

namespace tzw {

namespace
{
bool hasReadyRevision(const TerrainMeshCacheEntry* entry)
{
	return entry && entry->state == TerrainMeshState::Ready && entry->request.revision == entry->revision
		&& ((entry->pendingMesh && entry->pendingRevision == entry->revision)
			|| (entry->mesh && entry->meshRevision == entry->revision));
}

TerrainOctreeNode* findCoveringNode(const TerrainRenderSet& cut, TerrainOctreeNode* node)
{
	for (; node; node = node->parent())
	{
		if (cut.contains(node->key()))
		{
			return node;
		}
	}
	return nullptr;
}

bool touchesCoarseSamples(const TerrainEditBounds& edit, const TerrainRegion& coarse)
{
	// canStitchNeighbor reads fine and coarse corners inside the coarse owner,
	// including its positive endpoint. The caller already clipped to the fine halo.
	const vec3i low = coarse.voxelMin;
	const vec3i high = coarse.cellMaxExclusive();
	return edit.voxelMin.x <= high.x && edit.voxelMaxExclusive.x > low.x
		&& edit.voxelMin.y <= high.y && edit.voxelMaxExclusive.y > low.y
		&& edit.voxelMin.z <= high.z && edit.voxelMaxExclusive.z > low.z;
}
}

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
	return hasReadyRevision(entry) && entry->request.seams == seams;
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
		if (!hasReadyRevision(entry))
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

void TerrainMeshCache::publishReadyMeshes(const TerrainRenderSet& target,
	const std::vector<TerrainMeshSeamSet>& seams, TerrainRenderSet& active)
{
	// A handoff includes the meshes that change ownership of shared edges.
	// The pending request can already describe a different cut than the displayed mesh.
	using Node = TerrainOctreeNode;
	std::unordered_set<Node*> covered;
	std::unordered_set<Node*> changing;
	std::unordered_set<Node*> held;
	std::vector<Node*> waiting;
	std::unordered_map<Node*, std::vector<Node*>> linked;
	auto link = [&](Node* a, Node* b)
	{
		linked[a].push_back(b);
		linked[b].push_back(a);
	};
	for (Node* node : active.nodes())
	{
		if (Node* parent = findCoveringNode(target, node))
		{
			covered.insert(parent);
		}
	}
	for (size_t i = 0; i < target.size(); ++i)
	{
		Node* node = target.nodes()[i];
		if (node->isDirty() || !hasFreshReadyMesh(node->key(), seams[i]))
		{
			waiting.push_back(node);
			held.insert(node);
		}
		else if (active.contains(node->key()) && !find(node->key())->pendingMesh)
		{
			continue;
		}
		changing.insert(node);
		if (Node* cover = findCoveringNode(active, node); cover && cover != node)
		{
			covered.insert(node);
			link(cover, node);
		}
	}

	// Connect only changes bordering displayed terrain. Uncovered space can
	// stream in incrementally, and unchanged leaves separate independent swaps.
	for (size_t i = 0; i < target.size(); ++i)
	{
		Node* node = target.nodes()[i];
		if (!changing.count(node) || !covered.count(node))
		{
			continue;
		}
		for (const auto& neighbor : seams[i].neighbors)
		{
			Node* other = target.findNode(neighbor.key);
			if (changing.count(other) && (!covered.count(other) || node->key() < neighbor.key))
			{
				link(node, other);
			}
		}
	}
	for (size_t i = 0; i < waiting.size(); ++i)
	{
		auto it = linked.find(waiting[i]);
		if (it == linked.end())
		{
			continue;
		}
		for (Node* node : it->second)
		{
			if (held.insert(node).second)
			{
				waiting.push_back(node);
			}
		}
	}

	TerrainRenderSet publish;
	for (Node* node : target.nodes())
	{
		if (changing.count(node) && !held.count(node))
		{
			publish.addNode(node);
		}
	}
	std::vector<TerrainNodeKey> remove;
	for (TerrainOctreeNode* node : active.nodes())
	{
		// A waiting fine leaf holds its displayed ancestor. A waiting coarse
		// leaf holds all displayed descendants, even across multiple levels.
		if (!target.contains(node->key()) && !held.count(node)
			&& !held.count(findCoveringNode(target, node)))
		{
			remove.push_back(node->key());
		}
	}
	if (!commitReadyMeshes(publish))
	{
		return;
	}
	for (const TerrainNodeKey& key : remove)
	{
		active.removeNode(key);
	}
	for (TerrainOctreeNode* node : publish.nodes())
	{
		if (!active.contains(node->key()))
		{
			active.addNode(node);
		}
	}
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
	TerrainMeshCacheEntry& entry = ensure(key);
	entry.state = TerrainMeshState::Empty;
	entry.pendingMesh.reset();
	entry.pendingRevision = 0;
	for (const auto& [coarse, check] : entry.stitchCompatibility)
	{
		if (check.plan == m_stitchPlan)
		{
			m_invalidatedStitches.push_back({key, coarse, check.compatible});
		}
	}
	entry.stitchCompatibility.clear();
	++entry.revision;
	entry.request.revision = entry.revision;
}

void TerrainMeshCache::invalidateInBounds(const TerrainEditBounds& bounds, const TerrainOctreeConfig& config, bool densityChanged)
{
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
		const vec3i cellMax = region.cellMaxExclusive();
		// Stitching reads coarse corners two strides away, including the positive endpoint.
		const vec3i paddedMin(
			region.voxelMin.x - 2 * s,
			region.voxelMin.y - 2 * s,
			region.voxelMin.z - 2 * s);
		const vec3i paddedMax(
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
		if (densityChanged)
		{
			for (auto it = entry.stitchCompatibility.begin(); it != entry.stitchCompatibility.end();)
			{
				if (!touchesCoarseSamples(bounds, config.regionForKey(it->first)))
				{
					++it;
					continue;
				}
				if (it->second.plan == m_stitchPlan)
				{
					m_invalidatedStitches.push_back({key, it->first, it->second.compatible});
				}
				it = entry.stitchCompatibility.erase(it);
			}
		}
		++entry.revision;
		entry.request.revision = entry.revision;
	}
}

void TerrainMeshCache::beginStitchPlan()
{
	++m_stitchPlan;
	m_invalidatedStitches.clear();
}

bool TerrainMeshCache::canStitch(const TerrainOctreeNode& fine, const TerrainMeshNeighbor& coarse,
	const TerrainOctreeConfig& config, const TerrainSampler& sampler, GameMap* map, float currentTimeSeconds)
{
	TerrainMeshCacheEntry& entry = ensure(fine.key());
	entry.lastTouchedTimeSeconds = currentTimeSeconds;
	auto [it, inserted] = entry.stitchCompatibility.try_emplace(coarse.key);
	if (inserted)
	{
		it->second.compatible = sampler.canStitchNeighbor(map, makeTerrainMeshRequest(fine, config, 0), coarse);
	}
	it->second.plan = m_stitchPlan;
	return it->second.compatible;
}

bool TerrainMeshCache::stitchRequirementsChanged(const TerrainOctree& octree, const TerrainSampler& sampler,
	GameMap* map, float currentTimeSeconds)
{
	// Track rejected pairs as well: removing a feature can make a previously
	// forced subdivision unnecessary. Unrelated edits do not reach this path.
	bool changed = false;
	for (const InvalidatedStitch& check : m_invalidatedStitches)
	{
		const TerrainOctreeNode* fine = octree.findNode(check.fine);
		const TerrainRegion region = octree.config().regionForKey(check.coarse);
		const TerrainMeshNeighbor coarse{check.coarse, region, region.sampleStride(octree.config().meshCellCount)};
		if (!fine || canStitch(*fine, coarse, octree.config(), sampler, map, currentTimeSeconds) != check.wasCompatible)
		{
			changed = true;
			break;
		}
	}
	m_invalidatedStitches.clear();
	return changed;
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
	beginStitchPlan();
	m_entries.clear();
	m_retiredMeshes.clear();
}

size_t TerrainMeshCache::size() const
{
	return m_entries.size();
}

} // namespace tzw
