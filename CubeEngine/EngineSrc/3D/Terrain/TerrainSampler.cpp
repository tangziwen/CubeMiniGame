#include "TerrainSampler.h"

#include "GameMapConfig.h"

#include <algorithm>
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
	sampleOrigin = vec3i();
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

TerrainSampler::TerrainSampler(const vec3i& domainSize)
	: m_domainSize(domainSize)
{
}

void TerrainSampler::setDomainSize(const vec3i& domainSize)
{
	m_domainSize = domainSize;
}

const vec3i& TerrainSampler::domainSize() const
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
		- vec3i(MIN_PADDING) * request.sampleStride;
	outBuffer.voxels.resize(static_cast<size_t>(outBuffer.voxelSize * outBuffer.voxelSize * outBuffer.voxelSize));

	for (int x = 0; x < outBuffer.voxelSize; ++x)
	{
		for (int z = 0; z < outBuffer.voxelSize; ++z)
		{
			for (int y = 0; y < outBuffer.voxelSize; ++y)
			{
				const vec3i globalSample = outBuffer.sampleOrigin
					+ vec3i(x, y, z) * request.sampleStride;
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
	if (!map || !request.isValid() || neighbor.sampleStride != 2 * request.sampleStride)
	{
		return false;
	}

	const int stride = request.sampleStride;
	const int coarseStride = neighbor.sampleStride;
	std::unordered_map<vec3i, unsigned char> densities;
	std::unordered_map<vec3i, bool> coarseSurfaces;
	auto density = [&](const vec3i& point)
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
	auto hasSurface = [&](const vec3i& origin, int step)
	{
		const bool firstInside = density(origin) < 128;
		for (int corner = 1; corner < 8; ++corner)
		{
			const vec3i point = origin
				+ vec3i(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1) * step;
			if ((density(point) < 128) != firstInside)
			{
				return true;
			}
		}
		return false;
	};

	const vec3i fineMin = request.region.voxelMin;
	const vec3i fineMax = request.region.cellMaxExclusive();
	const vec3i coarseMin = neighbor.region.voxelMin;
	const vec3i coarseMax = neighbor.region.cellMaxExclusive();
	const vec3i low(std::max(fineMin.x, coarseMin.x), std::max(fineMin.y, coarseMin.y),
		std::max(fineMin.z, coarseMin.z));
	const vec3i high(std::min(fineMax.x, coarseMax.x), std::min(fineMax.y, coarseMax.y),
		std::min(fineMax.z, coarseMax.z));

	// A coarse vertex can exist even when snapping would fold two crossings
	// onto the same edge. Check the shared lattice, including diagonal contacts.
	for (int x = low.x; x <= high.x; x += stride)
	{
		for (int y = low.y; y <= high.y; y += stride)
		{
			for (int z = low.z; z <= high.z; z += stride)
			{
				const vec3i p(x, y, z);
				const vec3i delta = p % coarseStride;
				if (delta == vec3i())
				{
					continue;
				}
				// Edge midpoint or face center: its sign must occur at an enclosing
				// coarse corner, otherwise the coarse boundary loses a feature.
				const bool inside = density(p) < 128;
				if ((density(p - delta) < 128) == inside || (density(p + delta) < 128) == inside)
				{
					continue;
				}
				if (delta.x + delta.y + delta.z == stride)
				{
					return false;
				}
				// At a face center check the other diagonal too.
				const vec3i diagonal = delta.x != 0
					? vec3i(-delta.x, delta.y, delta.z) : vec3i(0, -delta.y, delta.z);
				if ((density(p - diagonal) < 128) != inside && (density(p + diagonal) < 128) != inside)
				{
					return false;
				}
			}
		}
	}

	// Only the overlap of the one-cell halo with this neighbor can snap to it.
	for (int x = std::max(fineMin.x - stride, coarseMin.x); x < std::min(fineMax.x + stride, coarseMax.x); x += stride)
	{
		for (int y = std::max(fineMin.y - stride, coarseMin.y); y < std::min(fineMax.y + stride, coarseMax.y); y += stride)
		{
			for (int z = std::max(fineMin.z - stride, coarseMin.z); z < std::min(fineMax.z + stride, coarseMax.z); z += stride)
			{
				const vec3i origin(x, y, z);
				if (!hasSurface(origin, stride))
				{
					continue;
				}
				const vec3i coarseOrigin = (origin / coarseStride) * coarseStride;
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

bool TerrainSampler::isInDomain(const vec3i& sample) const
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
