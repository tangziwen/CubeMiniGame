#pragma once

#include "../../Math/AABB.h"
#include "../../Math/vec3.h"
#include "../../Math/vec3i.h"

#include <cstddef>
#include <functional>
#include <string>

namespace tzw {

struct TerrainNodeKey
{
	int level = 0;
	int x = 0;
	int y = 0;
	int z = 0;

	TerrainNodeKey() = default;
	TerrainNodeKey(int theLevel, int theX, int theY, int theZ);

	bool operator==(const TerrainNodeKey& other) const;
	bool operator!=(const TerrainNodeKey& other) const;
	bool operator<(const TerrainNodeKey& other) const;

	bool isRoot() const;
	TerrainNodeKey parent() const;
	TerrainNodeKey child(int childIndex) const;
	bool isAncestorOf(const TerrainNodeKey& other) const;
	bool isDescendantOf(const TerrainNodeKey& other) const;
	std::string toString() const;
};

struct TerrainRegion
{
	vec3i voxelMin;
	int cellSize = 0;

	TerrainRegion() = default;
	TerrainRegion(const vec3i& theVoxelMin, int theCellSize);

	vec3i cellMaxExclusive() const;
	vec3i sampleMin() const;
	vec3i sampleMaxInclusive() const;
	bool containsCell(const vec3i& voxel) const;
	bool containsSample(const vec3i& voxel) const;
	int sampleStride(int meshCellCount) const;
	int sampleLodPower(int meshCellCount) const;
	vec3 worldMin(const vec3& mapOffset, float blockSize) const;
	vec3 worldMax(const vec3& mapOffset, float blockSize) const;
	vec3 worldCenter(const vec3& mapOffset, float blockSize) const;
	AABB worldAABB(const vec3& mapOffset, float blockSize) const;
};

struct TerrainOctreeConfig
{
	int rootCellSize = 16;
	int leafCellSize = 16;
	int meshCellCount = 16;
	int maxDepth = 0;
	float blockSize = 1.0f;
	vec3 mapOffset;
	vec3i domainSize = vec3i(16, 16, 16);

	static TerrainOctreeConfig fromVoxelDomain(int widthVoxels, int heightVoxels, int depthVoxels,
		int theMeshCellCount, float theBlockSize, const vec3& theMapOffset);

	bool isValid() const;
	int cellSizeForLevel(int level) const;
	TerrainRegion rootRegion() const;
	TerrainRegion regionForKey(const TerrainNodeKey& key) const;
};

struct TerrainEditBounds
{
	vec3i voxelMin;
	vec3i voxelMaxExclusive;
};

bool terrainIsPowerOfTwo(int value);
int terrainNextPowerOfTwo(int value);
int terrainLog2(int value);

} // namespace tzw

namespace std {

template<>
struct hash<tzw::TerrainNodeKey>
{
	size_t operator()(const tzw::TerrainNodeKey& value) const noexcept;
};

} // namespace std
