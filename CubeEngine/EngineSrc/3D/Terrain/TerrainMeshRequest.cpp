#include "TerrainMeshRequest.h"

#include "TerrainOctreeNode.h"
#include "GameMapConfig.h"
#include "TerrainNeighborResolver.h"
#include <algorithm>

namespace tzw {

TerrainMeshSeamSet makeTerrainMeshSeams(const TerrainOctree& octree,
	const TerrainRenderSet& renderSet, const TerrainOctreeNode& node)
{
	TerrainMeshSeamSet seams;
	TerrainNeighborResolver resolver;
	TerrainRenderSet::NodeList touching;
	renderSet.findTouchingNodes(node.key(), touching);
	const auto neighbors = resolver.findNeighbors(node, touching);
	for (size_t i = 0; i < neighbors.size(); ++i)
	{
		const auto& relation = neighbors[i];
		TerrainMeshSeamFace& face = seams.faces[i];
		face.levelDelta = relation.levelDelta;

		if (relation.isBoundary || !relation.exists)
		{
			face.mode = TerrainMeshSeamMode::Boundary;
		}
		else if (relation.isSameLevel)
		{
			face.mode = TerrainMeshSeamMode::SameLevel;
		}
		else if (relation.isCoarser && relation.levelDelta == -1)
		{
			face.mode = TerrainMeshSeamMode::StitchToCoarser;
		}
		else if (relation.isFiner && relation.levelDelta == 1)
		{
			face.mode = TerrainMeshSeamMode::SuppressForFiner;
			face.finerCoverageMask = relation.finerCoverageMask;
		}
		else
		{
			face.mode = TerrainMeshSeamMode::Invalid;
		}
	}
	seams.neighbors.reserve(touching.size());
	for (TerrainOctreeNode* neighbor : touching)
	{
		seams.neighbors.push_back({ neighbor->key(), neighbor->region(),
			neighbor->region().sampleStride(octree.config().meshCellCount) });
	}
	std::sort(seams.neighbors.begin(), seams.neighbors.end(),
		[](const TerrainMeshNeighbor& left, const TerrainMeshNeighbor& right)
	{
		return left.key < right.key;
	});
	return seams;
}

bool TerrainMeshNeighbor::operator==(const TerrainMeshNeighbor& other) const
{
	return key == other.key && region.voxelMin == other.region.voxelMin
		&& region.cellSize == other.region.cellSize && sampleStride == other.sampleStride;
}

bool TerrainMeshSeamFace::operator==(const TerrainMeshSeamFace& other) const
{
	return mode == other.mode
		&& levelDelta == other.levelDelta
		&& finerCoverageMask == other.finerCoverageMask;
}

bool TerrainMeshSeamFace::operator!=(const TerrainMeshSeamFace& other) const
{
	return !(*this == other);
}

bool TerrainMeshSeamSet::operator==(const TerrainMeshSeamSet& other) const
{
	for (size_t i = 0; i < faces.size(); ++i)
	{
		if (faces[i] != other.faces[i])
			return false;
	}
	return neighbors == other.neighbors;
}

bool TerrainMeshSeamSet::operator!=(const TerrainMeshSeamSet& other) const
{
	return !(*this == other);
}

uint32_t TerrainMeshSeamSet::signature() const
{
	uint32_t sig = 0;
	for (const auto& face : faces)
	{
		sig = sig * 31 + static_cast<uint32_t>(face.mode);
		sig = sig * 31 + static_cast<uint32_t>(face.levelDelta);
		sig = sig * 31 + static_cast<uint32_t>(face.finerCoverageMask);
	}
	for (const auto& neighbor : neighbors)
	{
		sig = sig * 31 + static_cast<uint32_t>(neighbor.key.level);
		sig = sig * 31 + static_cast<uint32_t>(neighbor.key.x);
		sig = sig * 31 + static_cast<uint32_t>(neighbor.key.y);
		sig = sig * 31 + static_cast<uint32_t>(neighbor.key.z);
	}
	return sig;
}

bool TerrainMeshSeamSet::hasTransition() const
{
	for (const auto& face : faces)
	{
		if (face.mode == TerrainMeshSeamMode::StitchToCoarser)
			return true;
	}
	return false;
}

bool TerrainMeshRequest::isValid() const
{
	return region.cellSize > 0
		&& meshCellCount > 0
		&& sampleStride > 0
		&& sampleLodPower >= 0
		&& voxelSize > 0
		&& blockSize > 0.0f
		&& domainSize.x > 0
		&& domainSize.y > 0
		&& domainSize.z > 0
		&& seamSignature == seams.signature()
		&& region.sampleStride(meshCellCount) == sampleStride
		&& region.sampleLodPower(meshCellCount) == sampleLodPower;
}

TerrainMeshRequest makeTerrainMeshRequest(const TerrainOctreeNode& node,
	const TerrainOctreeConfig& config, int revision)
{
	return makeTerrainMeshRequest(node, config, revision, TerrainMeshSeamSet());
}

TerrainMeshRequest makeTerrainMeshRequest(const TerrainOctreeNode& node,
	const TerrainOctreeConfig& config, int revision,
	const TerrainMeshSeamSet& seams)
{
	TerrainMeshRequest request;
	if (!config.isValid())
	{
		return request;
	}

	request.key = node.key();
	request.region = node.region();
	request.meshCellCount = config.meshCellCount;
	request.sampleStride = request.region.sampleStride(request.meshCellCount);
	request.sampleLodPower = request.region.sampleLodPower(request.meshCellCount);
	request.voxelSize = request.meshCellCount + MIN_PADDING + MAX_PADDING;
	request.mapOffset = config.mapOffset;
	request.blockSize = config.blockSize;
	request.revision = revision;
	request.domainSize = config.domainSize;
	request.seams = seams;
	request.seamSignature = request.seams.signature();
	return request;
}

} // namespace tzw
