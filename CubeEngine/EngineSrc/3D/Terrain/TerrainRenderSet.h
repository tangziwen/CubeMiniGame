#pragma once

#include "TerrainOctreeNode.h"

#include <unordered_map>
#include <vector>

namespace tzw {

class TerrainRenderSet
{
public:
	using NodeList = std::vector<TerrainOctreeNode*>;

	void clear();
	bool addNode(TerrainOctreeNode* node);
	bool removeNode(const TerrainNodeKey& key);
	TerrainOctreeNode* findNode(const TerrainNodeKey& key) const;
	bool contains(const TerrainNodeKey& key) const;
	bool conflictsWith(const TerrainNodeKey& key) const;
	void findCoarserNeighbors(const TerrainNodeKey& key, int minLevelDelta, NodeList& neighbors) const;
	void findTouchingNodes(const TerrainNodeKey& key, NodeList& neighbors) const;
	const NodeList& nodes() const;
	size_t size() const;
	bool empty() const;

private:
	void collectTouchingNodes(const TerrainNodeKey& key, int dx, int dy, int dz, NodeList& neighbors) const;

	NodeList m_nodes;
	std::unordered_map<TerrainNodeKey, int> m_descendantCounts;
	std::unordered_map<TerrainNodeKey, TerrainOctreeNode*> m_nodeByKey;
};

} // namespace tzw
