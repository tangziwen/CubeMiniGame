#include "TerrainSampler.h"

#include "GameMapConfig.h"

#include <cmath>
#include <unordered_map>

namespace tzw {

void TerrainSampleBuffer::clear()
{
	voxels.clear();
	voxelSize = 0;
	meshCellCount = 0;
	sampleStride = 0;
	sampleLodPower = -1;
	minPadding = 0;
	maxPadding = 0;
	sampleOrigin = TerrainInt3();
	region = TerrainRegion();
}

bool TerrainSampleBuffer::isValid() const
{
	return voxelSize > 0
		&& meshCellCount > 0
		&& sampleStride > 0
		&& sampleLodPower >= 0
		&& voxels.size() == static_cast<size_t>(voxelSize * voxelSize * voxelSize);
}

int TerrainSampleBuffer::index(int x, int y, int z) const
{
	return x * voxelSize * voxelSize + y * voxelSize + z;
}

TerrainSampler::TerrainSampler()
	: m_domainSize(GAME_MAP_WIDTH_VOXELS, GAME_MAP_HEIGHT_VOXELS, GAME_MAP_DEPTH_VOXELS)
{
}

TerrainSampler::TerrainSampler(const TerrainInt3& domainSize)
	: m_domainSize(domainSize)
{
}

void TerrainSampler::setDomainSize(const TerrainInt3& domainSize)
{
	m_domainSize = domainSize;
}

const TerrainInt3& TerrainSampler::domainSize() const
{
	return m_domainSize;
}

bool TerrainSampler::sample(const TerrainMeshRequest& request, TerrainSampleBuffer& outBuffer) const
{
	return sample(GameMap::shared(), request, outBuffer);
}

bool TerrainSampler::sample(GameMap* map, const TerrainMeshRequest& request,
	TerrainSampleBuffer& outBuffer) const
{
	outBuffer.clear();
	if (!map || !request.isValid())
	{
		return false;
	}

	outBuffer.voxelSize = request.voxelSize;
	outBuffer.meshCellCount = request.meshCellCount;
	outBuffer.sampleStride = request.sampleStride;
	outBuffer.sampleLodPower = request.sampleLodPower;
	outBuffer.minPadding = MIN_PADDING;
	outBuffer.maxPadding = MAX_PADDING;
	outBuffer.region = request.region;
	outBuffer.sampleOrigin = request.region.sampleMin()
		- TerrainInt3(MIN_PADDING, MIN_PADDING, MIN_PADDING) * request.sampleStride;
	outBuffer.voxels.resize(static_cast<size_t>(outBuffer.voxelSize * outBuffer.voxelSize * outBuffer.voxelSize));

	for (int x = 0; x < outBuffer.voxelSize; ++x)
	{
		for (int z = 0; z < outBuffer.voxelSize; ++z)
		{
			for (int y = 0; y < outBuffer.voxelSize; ++y)
			{
				const TerrainInt3 globalSample = outBuffer.sampleOrigin
					+ TerrainInt3(x, y, z) * request.sampleStride;
				const int index = outBuffer.index(x, y, z);
				voxelInfo voxel = makeEmptyVoxel();
				if (isInDomain(globalSample))
				{
					voxel.w = map->sampleVoxelDensity(globalSample.x, globalSample.y, globalSample.z);
				}
				outBuffer.voxels[index] = voxel;
			}
		}
	}
	return true;
}

bool TerrainSampler::canStitchNeighbor(GameMap* map, const TerrainMeshRequest& request,
	const TerrainMeshNeighbor& neighbor) const
{
	if (!map || !request.isValid() || neighbor.sampleStride <= request.sampleStride)
	{
		return false;
	}

	const int stride = request.sampleStride;
	const int coarseStride = neighbor.sampleStride;
	std::unordered_map<TerrainInt3, unsigned char> densities;
	std::unordered_map<TerrainInt3, bool> coarseSurfaces;
	auto density = [&](const TerrainInt3& point)
	{
		auto found = densities.find(point);
		if (found != densities.end())
		{
			return found->second;
		}
		const unsigned char value = isInDomain(point)
			? map->sampleVoxelDensity(point.x, point.y, point.z) : 255;
		densities.emplace(point, value);
		return value;
	};
	auto hasSurface = [&](const TerrainInt3& origin, int step)
	{
		const bool firstInside = density(origin) < 128;
		for (int corner = 1; corner < 8; ++corner)
		{
			const TerrainInt3 point = origin
				+ TerrainInt3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1) * step;
			if ((density(point) < 128) != firstInside)
			{
				return true;
			}
		}
		return false;
	};

	// Only cells outside the fine node snap. Check face, edge and corner neighbors
	// against their actual owning coarse cells before accepting the render cut.
	for (int x = -1; x <= request.meshCellCount; ++x)
	{
		for (int y = -1; y <= request.meshCellCount; ++y)
		{
			for (int z = -1; z <= request.meshCellCount; ++z)
			{
				const TerrainInt3 origin = request.region.sampleMin() + TerrainInt3(x, y, z) * stride;
				if (!neighbor.region.containsCell(origin))
				{
					continue;
				}
				if (!hasSurface(origin, stride))
				{
					continue;
				}
				const TerrainInt3 coarseOrigin(
					static_cast<int>(std::floor(static_cast<double>(origin.x) / coarseStride)) * coarseStride,
					static_cast<int>(std::floor(static_cast<double>(origin.y) / coarseStride)) * coarseStride,
					static_cast<int>(std::floor(static_cast<double>(origin.z) / coarseStride)) * coarseStride);
				auto found = coarseSurfaces.find(coarseOrigin);
				if (found == coarseSurfaces.end())
				{
					found = coarseSurfaces.emplace(coarseOrigin, hasSurface(coarseOrigin, coarseStride)).first;
				}
				if (!found->second)
				{
					return false;
				}
			}
		}
	}
	return true;
}

bool TerrainSampler::isInDomain(const TerrainInt3& sample) const
{
	return sample.x >= 0 && sample.y >= 0 && sample.z >= 0
		&& sample.x < m_domainSize.x
		&& sample.y < m_domainSize.y
		&& sample.z < m_domainSize.z;
}

voxelInfo TerrainSampler::makeEmptyVoxel() const
{
	voxelInfo result;
	result.w = 255;
	result.matInfo.matIndex1 = 0;
	result.matInfo.matIndex2 = 0;
	result.matInfo.matIndex3 = 0;
	result.matInfo.matBlendFactor = 0;
	return result;
}

} // namespace tzw
