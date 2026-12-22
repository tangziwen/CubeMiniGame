#include "TerrainRenderSet.h"

namespace tzw {

void TerrainRenderSet::clear()
{
	m_nodes.clear();
	m_descendantCounts.clear();
	m_nodeByKey.clear();
}

bool TerrainRenderSet::addNode(TerrainOctreeNode* node)
{
	if (!node || conflictsWith(node->key()))
	{
		return false;
	}

	m_nodes.push_back(node);
	for (TerrainNodeKey key = node->key(); key.level > 0;)
	{
		key = key.parent();
		++m_descendantCounts[key];
	}
	m_nodeByKey[node->key()] = node;
	return true;
}

bool TerrainRenderSet::removeNode(const TerrainNodeKey& key)
{
	if (!m_nodeByKey.erase(key))
	{
		return false;
	}

	for (TerrainNodeKey parent = key; parent.level > 0;)
	{
		parent = parent.parent();
		auto it = m_descendantCounts.find(parent);
		if (--it->second == 0) m_descendantCounts.erase(it);
	}
	for (auto it = m_nodes.begin(); it != m_nodes.end(); ++it)
	{
		if (*it && (*it)->key() == key)
		{
			m_nodes.erase(it);
			return true;
		}
	}
	return false;
}

TerrainOctreeNode* TerrainRenderSet::findNode(const TerrainNodeKey& key) const
{
	auto it = m_nodeByKey.find(key);
	return it != m_nodeByKey.end() ? it->second : nullptr;
}

bool TerrainRenderSet::contains(const TerrainNodeKey& key) const
{
	return findNode(key) != nullptr;
}

bool TerrainRenderSet::conflictsWith(const TerrainNodeKey& key) const
{
	if (m_descendantCounts.count(key)) return true;
	TerrainNodeKey current = key;
	while (!contains(current))
	{
		if (current.level <= 0) return false;
		current = current.parent();
	}
	return true;
}

void TerrainRenderSet::findCoarserNeighbors(const TerrainNodeKey& key, int minLevelDelta, NodeList& neighbors) const
{
	// Project the one-cell halo into each coarser level. Only outer faces,
	// edges and corners can reach a cell outside our own ancestor.
	for (int delta = minLevelDelta; delta < key.level; ++delta)
	{
		const int scale = 1 << delta;
		for (int z = (key.z - 1) / scale; z <= (key.z + 1) / scale; ++z)
		for (int y = (key.y - 1) / scale; y <= (key.y + 1) / scale; ++y)
		for (int x = (key.x - 1) / scale; x <= (key.x + 1) / scale; ++x)
		{
			if (x == key.x / scale && y == key.y / scale && z == key.z / scale) continue;
			TerrainOctreeNode* node = findNode(TerrainNodeKey(key.level - delta, x, y, z));
			if (node) neighbors.push_back(node);
		}
	}
}

void TerrainRenderSet::collectTouchingNodes(const TerrainNodeKey& key, int dx, int dy, int dz,
	NodeList& neighbors) const
{
	if (TerrainOctreeNode* node = findNode(key))
	{
		neighbors.push_back(node);
		return;
	}
	if (!m_descendantCounts.count(key)) return;
	// On each contact axis only the half facing the original leaf touches it.
	for (int i = 0; i < 8; ++i)
	{
		if (dx && ((i & 1) != 0) != (dx < 0)) continue;
		if (dy && ((i & 2) != 0) != (dy < 0)) continue;
		if (dz && ((i & 4) != 0) != (dz < 0)) continue;
		collectTouchingNodes(key.child(i), dx, dy, dz, neighbors);
	}
}

void TerrainRenderSet::findTouchingNodes(const TerrainNodeKey& key, NodeList& neighbors) const
{
	neighbors.clear();
	findCoarserNeighbors(key, 1, neighbors);
	for (int z = -1; z <= 1; ++z)
	for (int y = -1; y <= 1; ++y)
	for (int x = -1; x <= 1; ++x)
	{
		if (x == 0 && y == 0 && z == 0) continue;
		collectTouchingNodes(TerrainNodeKey(key.level, key.x + x, key.y + y, key.z + z), x, y, z, neighbors);
	}
}


const TerrainRenderSet::NodeList& TerrainRenderSet::nodes() const
{
	return m_nodes;
}

size_t TerrainRenderSet::size() const
{
	return m_nodes.size();
}

bool TerrainRenderSet::empty() const
{
	return m_nodes.empty();
}

} // namespace tzw
