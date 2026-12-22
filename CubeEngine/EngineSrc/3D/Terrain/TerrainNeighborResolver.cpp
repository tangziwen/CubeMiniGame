#include "TerrainNeighborResolver.h"

namespace tzw {

namespace
{
	int component(const vec3i& value, int axis)
	{
		switch (axis)
		{
		case 0:
			return value.x;
		case 1:
			return value.y;
		default:
			return value.z;
		}
	}

	bool rangesOverlapHalfOpen(int minA, int maxA, int minB, int maxB)
	{
		return minA < maxB && minB < maxA;
	}

	void faceTangentialAxes(TerrainNeighborFace face, int& tangent0, int& tangent1)
	{
		const int axis = static_cast<int>(face) / 2;
		tangent0 = (axis + 1) % 3;
		tangent1 = (axis + 2) % 3;
	}

	uint8_t finerCoverageMaskForFace(const TerrainRegion& selfRegion,
		const TerrainRegion& finerRegion, TerrainNeighborFace face)
	{
		const vec3i selfMax = selfRegion.cellMaxExclusive();
		const vec3i finerMax = finerRegion.cellMaxExclusive();
		int tangent0 = 0;
		int tangent1 = 0;
		faceTangentialAxes(face, tangent0, tangent1);

		const int min0 = component(selfRegion.voxelMin, tangent0);
		const int max0 = component(selfMax, tangent0);
		const int mid0 = (min0 + max0) / 2;
		const int min1 = component(selfRegion.voxelMin, tangent1);
		const int max1 = component(selfMax, tangent1);
		const int mid1 = (min1 + max1) / 2;

		const int finerMin0 = component(finerRegion.voxelMin, tangent0);
		const int finerMax0 = component(finerMax, tangent0);
		const int finerMin1 = component(finerRegion.voxelMin, tangent1);
		const int finerMax1 = component(finerMax, tangent1);

		uint8_t mask = 0;
		for (int half1 = 0; half1 < 2; ++half1)
		{
			const int halfMin1 = half1 == 0 ? min1 : mid1;
			const int halfMax1 = half1 == 0 ? mid1 : max1;
			if (!rangesOverlapHalfOpen(halfMin1, halfMax1, finerMin1, finerMax1))
			{
				continue;
			}
			for (int half0 = 0; half0 < 2; ++half0)
			{
				const int halfMin0 = half0 == 0 ? min0 : mid0;
				const int halfMax0 = half0 == 0 ? mid0 : max0;
				if (rangesOverlapHalfOpen(halfMin0, halfMax0, finerMin0, finerMax0))
				{
					mask |= static_cast<uint8_t>(1u << (half0 + half1 * 2));
				}
			}
		}
		return mask;
	}

	TerrainNeighborFace contactFace(const TerrainRegion& self, const TerrainRegion& other)
	{
		const vec3i selfMax = self.cellMaxExclusive();
		const vec3i otherMax = other.cellMaxExclusive();
		TerrainNeighborFace face = TerrainNeighborFace::Count;
		for (int axis = 0; axis < 3; ++axis)
		{
			const bool positive = component(selfMax, axis) == component(other.voxelMin, axis);
			if (!positive && component(otherMax, axis) != component(self.voxelMin, axis)) continue;
			if (face != TerrainNeighborFace::Count) return TerrainNeighborFace::Count;
			face = static_cast<TerrainNeighborFace>(2 * axis + (positive ? 1 : 0));
		}
		return face;
	}
}

TerrainNeighborRelation TerrainNeighborResolver::findNeighbor(const TerrainOctree& octree,
	const TerrainRenderSet& renderSet, const TerrainOctreeNode& node,
	TerrainNeighborFace face) const
{
	return findNeighbors(octree, renderSet, node)[static_cast<int>(face)];
}

std::array<TerrainNeighborRelation, 6> TerrainNeighborResolver::findNeighbors(
	const TerrainOctree&, const TerrainRenderSet& renderSet, const TerrainOctreeNode& node) const
{
	TerrainRenderSet::NodeList touching;
	renderSet.findTouchingNodes(node.key(), touching);
	return findNeighbors(node, touching);
}

std::array<TerrainNeighborRelation, 6> TerrainNeighborResolver::findNeighbors(
	const TerrainOctreeNode& node, const TerrainRenderSet::NodeList& touching) const
{
	std::array<TerrainNeighborRelation, 6> result;
	for (int i = 0; i < static_cast<int>(TerrainNeighborFace::Count); ++i)
	{
		const auto face = static_cast<TerrainNeighborFace>(i);
		result[i] = makeMissingRelation(node, face);
		TerrainNodeKey candidate;
		result[i].isBoundary = !offsetKey(node.key(), face, candidate);
	}
	for (TerrainOctreeNode* neighbor : touching)
	{
		const auto face = contactFace(node.region(), neighbor->region());
		if (face == TerrainNeighborFace::Count) continue;
		auto& relation = result[static_cast<int>(face)];
		if (neighbor->key().level <= node.key().level)
		{
			relation = makeRelation(node, neighbor, face);
			continue;
		}
		relation.exists = true;
		relation.isFiner = true;
		offsetKey(node.key(), face, relation.key);
		relation.levelDelta = neighbor->key().level - node.key().level;
		++relation.finerNeighborCount;
		relation.finerCoverageMask |= finerCoverageMaskForFace(node.region(), neighbor->region(), face);
	}
	return result;
}

std::vector<TerrainNeighborRelation> TerrainNeighborResolver::findFinerNeighbors(
	const TerrainRenderSet& renderSet, const TerrainOctreeNode& node, TerrainNeighborFace face) const
{
	TerrainRenderSet::NodeList touching;
	renderSet.findTouchingNodes(node.key(), touching);
	std::vector<TerrainNeighborRelation> result;
	for (TerrainOctreeNode* neighbor : touching)
	{
		if (neighbor->key().level > node.key().level && contactFace(node.region(), neighbor->region()) == face)
			result.push_back(makeRelation(node, neighbor, face));
	}
	return result;
}

TerrainNeighborRelation TerrainNeighborResolver::makeMissingRelation(
	const TerrainOctreeNode& node, TerrainNeighborFace face) const
{
	TerrainNeighborRelation relation;
	relation.face = face;
	relation.key = node.key();
	return relation;
}

TerrainNeighborRelation TerrainNeighborResolver::makeRelation(const TerrainOctreeNode& self,
	TerrainOctreeNode* neighbor, TerrainNeighborFace face) const
{
	TerrainNeighborRelation relation = makeMissingRelation(self, face);
	if (!neighbor)
	{
		return relation;
	}

	relation.node = neighbor;
	relation.key = neighbor->key();
	relation.exists = true;
	relation.levelDelta = neighbor->key().level - self.key().level;
	relation.isSameLevel = relation.levelDelta == 0;
	relation.isCoarser = relation.levelDelta < 0;
	relation.isFiner = relation.levelDelta > 0;
	relation.finerNeighborCount = relation.isFiner ? 1 : 0;
	return relation;
}

bool TerrainNeighborResolver::offsetKey(const TerrainNodeKey& key, TerrainNeighborFace face,
	TerrainNodeKey& outKey) const
{
	outKey = key;
	switch (face)
	{
	case TerrainNeighborFace::NegativeX:
		--outKey.x;
		break;
	case TerrainNeighborFace::PositiveX:
		++outKey.x;
		break;
	case TerrainNeighborFace::NegativeY:
		--outKey.y;
		break;
	case TerrainNeighborFace::PositiveY:
		++outKey.y;
		break;
	case TerrainNeighborFace::NegativeZ:
		--outKey.z;
		break;
	case TerrainNeighborFace::PositiveZ:
		++outKey.z;
		break;
	default:
		return false;
	}

	const int maxCoord = 1 << key.level;
	return outKey.x >= 0 && outKey.y >= 0 && outKey.z >= 0
		&& outKey.x < maxCoord && outKey.y < maxCoord && outKey.z < maxCoord;
}

} // namespace tzw
