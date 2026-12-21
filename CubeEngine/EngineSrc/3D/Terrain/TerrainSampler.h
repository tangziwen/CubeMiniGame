#pragma once

#include "TerrainMeshRequest.h"
#include "GameMap.h"

#include <vector>

namespace tzw {

struct TerrainSampleBuffer
{
	std::vector<voxelInfo> voxels;
	int voxelSize = 0;
	int meshCellCount = 0;
	int sampleStride = 0;
	int sampleLodPower = -1;
	int minPadding = 0;
	int maxPadding = 0;
	vec3i sampleOrigin;
	TerrainRegion region;

	void clear();
	bool isValid() const;
	int index(int x, int y, int z) const;
};

class TerrainSampler
{
public:
	TerrainSampler();
	explicit TerrainSampler(const vec3i& domainSize);

	void setDomainSize(const vec3i& domainSize);
	const vec3i& domainSize() const;

	bool sample(const TerrainMeshRequest& request, TerrainSampleBuffer& outBuffer) const;
	bool sample(GameMap* map, const TerrainMeshRequest& request, TerrainSampleBuffer& outBuffer) const;
	bool canStitchNeighbor(GameMap* map, const TerrainMeshRequest& request,
		const TerrainMeshNeighbor& neighbor) const;

private:
	bool isInDomain(const vec3i& sample) const;
	voxelInfo makeEmptyVoxel() const;

	vec3i m_domainSize;
};

} // namespace tzw
