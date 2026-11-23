#include "SurfaceNets.h"

#include "GameMap.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <map>

namespace tzw {

namespace {
	int getIndex(int x, int y, int z, int voxelSize)
	{
		return z + y * voxelSize + x * voxelSize * voxelSize;
	}

	unsigned char getValue(const voxelInfo* srcData, int voxelSize, int x, int y, int z)
	{
		return srcData[getIndex(x, y, z, voxelSize)].w;
	}

	bool samePosition(const vec3& a, const vec3& b)
	{
		return (a - b).squaredLength() <= 1e-8f;
	}

	const std::array<std::array<std::array<int, 3>, 2>, 12>& edgePairs()
	{
		static const std::array<std::array<std::array<int, 3>, 2>, 12> pairs = {{
			{{{{0, 0, 0}}, {{1, 0, 0}}}},
			{{{{1, 0, 0}}, {{1, 1, 0}}}},
			{{{{1, 1, 0}}, {{0, 1, 0}}}},
			{{{{0, 1, 0}}, {{0, 0, 0}}}},
			{{{{0, 0, 1}}, {{1, 0, 1}}}},
			{{{{1, 0, 1}}, {{1, 1, 1}}}},
			{{{{1, 1, 1}}, {{0, 1, 1}}}},
			{{{{0, 1, 1}}, {{0, 0, 1}}}},
			{{{{0, 0, 0}}, {{0, 0, 1}}}},
			{{{{1, 0, 0}}, {{1, 0, 1}}}},
			{{{{1, 1, 0}}, {{1, 1, 1}}}},
			{{{{0, 1, 0}}, {{0, 1, 1}}}}
		}};
		return pairs;
	}

	VertexData makeVertexData(vec3 position, const voxelInfo& voxel)
	{
		VertexData vertex(position);
		vertex.m_matIndex[0] = voxel.matInfo.matIndex1;
		vertex.m_matIndex[1] = voxel.matInfo.matIndex2;
		vertex.m_matIndex[2] = voxel.matInfo.matIndex3;
		const float factor1 = HIGH_FOUR_BIT(voxel.matInfo.matBlendFactor) / 15.f;
		const float factor2 = LOW_FOUR_BIT(voxel.matInfo.matBlendFactor) / 15.f;
		vertex.m_matBlendFactor = vec3(factor1, factor2, 1.f - factor1 - factor2);
		vertex.m_texCoord = position.xz();
		return vertex;
	}

	vec4 debugLodColor(int lodPower)
	{
		static const vec4 colors[] =
		{
			vec4(0, 1, 0, 1),
			vec4(1, 0, 0, 1),
			vec4(0, 0, 1, 1),
			vec4(1, 0, 1, 1),
			vec4(0, 1, 1, 1),
			vec4(1, 0.6f, 0, 1),
			vec4(0.5f, 1, 0, 1),
			vec4(0.4f, 0.4f, 1, 1),
		};
		const int colorCount = sizeof(colors) / sizeof(colors[0]);
		return colors[std::max(lodPower, 0) % colorCount];
	}

	vec4 applyLodCheckerboard(const vec4& color, const SurfaceNetsGenerateConfig& config)
	{
		if (!config.debugLodCheckerboardEnabled)
		{
			return color;
		}
		const int parity = (config.nodeKey.x + config.nodeKey.y + config.nodeKey.z) & 1;
		const float multiplier = parity ? 0.6f : 1.0f;
		return vec4(color.x * multiplier, color.y * multiplier, color.z * multiplier, color.w);
	}

	void addTriangleIfValid(Mesh* mesh, int i0, int i1, int i2)
	{
		if (i0 < 0 || i1 < 0 || i2 < 0)
		{
			return;
		}
		if (i0 == i1 || i1 == i2 || i0 == i2)
		{
			return;
		}
		const vec3& p0 = mesh->m_vertices[i0].m_pos;
		const vec3& p1 = mesh->m_vertices[i1].m_pos;
		const vec3& p2 = mesh->m_vertices[i2].m_pos;
		if (samePosition(p0, p1) || samePosition(p1, p2) || samePosition(p0, p2))
		{
			return;
		}
		mesh->addIndex(i0);
		mesh->addIndex(i1);
		mesh->addIndex(i2);
	}

	void addQuad(Mesh* mesh, int c1, int c2, int c3, int c4, bool flipWinding)
	{
		if (c1 == -1 || c2 == -1 || c3 == -1 || c4 == -1)
		{
			return;
		}
		const vec3& p0 = mesh->m_vertices[c1].m_pos;
		const vec3& p1 = mesh->m_vertices[c2].m_pos;
		const vec3& p2 = mesh->m_vertices[c3].m_pos;
		const vec3& p3 = mesh->m_vertices[c4].m_pos;
		const vec3 first = vec3::CrossProduct(p1 - p0, p2 - p0);
		const vec3 second = vec3::CrossProduct(p2 - p0, p3 - p0);
		const vec3 normal = first + second;
		const vec3 alternateFirst = vec3::CrossProduct(p1 - p0, p3 - p0);
		const vec3 alternateSecond = vec3::CrossProduct(p2 - p1, p3 - p1);
		const float quality = std::min(vec3::DotProduct(first, normal), vec3::DotProduct(second, normal));
		const float alternateQuality = std::min(vec3::DotProduct(alternateFirst, normal),
			vec3::DotProduct(alternateSecond, normal));
		// Snapping can make a quad concave. Keep the diagonal inside the polygon.
		if (quality < 0.0f && alternateQuality > quality)
		{
			if (flipWinding)
			{
				addTriangleIfValid(mesh, c1, c4, c2);
				addTriangleIfValid(mesh, c2, c4, c3);
			}
			else
			{
				addTriangleIfValid(mesh, c1, c2, c4);
				addTriangleIfValid(mesh, c2, c3, c4);
			}
			return;
		}
		if (flipWinding)
		{
			addTriangleIfValid(mesh, c1, c3, c2);
			addTriangleIfValid(mesh, c1, c4, c3);
		}
		else
		{
			addTriangleIfValid(mesh, c1, c2, c3);
			addTriangleIfValid(mesh, c1, c3, c4);
		}
	}

	struct CellVertex
	{
		TerrainNodeKey owner;
		int stride = 0;
		int index = -1;
	};

} // namespace

SurfaceNets::SurfaceNets()
{
}

void SurfaceNets::generate(Mesh* mesh, const voxelInfo* srcData,
	const SurfaceNetsGenerateConfig& config)
{
	const int size = config.voxelSize;
	const int first = config.minPadding;
	const int end = first + config.cellCount;
	const int stride = config.sampleStride;
	if (!mesh || !srcData || stride <= 0 || config.cellCount <= 0
		|| first <= 0 || end + 1 >= size || config.blockSize <= 0.0f)
	{
		return;
	}

	GameMap* map = GameMap::shared();
	auto density = [&](const TerrainInt3& point) -> unsigned char
	{
		if (point.x < 0 || point.y < 0 || point.z < 0
			|| point.x >= config.domainSize.x || point.y >= config.domainSize.y
			|| point.z >= config.domainSize.z)
		{
			return 255;
		}
		const TerrainInt3 delta = point - config.sampleOrigin;
		if (delta.x >= 0 && delta.y >= 0 && delta.z >= 0
			&& delta.x % stride == 0 && delta.y % stride == 0 && delta.z % stride == 0)
		{
			const TerrainInt3 local(delta.x / stride, delta.y / stride, delta.z / stride);
			if (local.x < size && local.y < size && local.z < size)
			{
				return getValue(srcData, size, local.x, local.y, local.z);
			}
		}
		return map->sampleVoxelDensity(point.x, point.y, point.z);
	};

	std::vector<CellVertex> cells(size * size * size);
	std::map<std::array<int, 4>, int> vertices;
	for (int x = first - 1; x <= end; ++x)
	{
		for (int y = first - 1; y <= end; ++y)
		{
			for (int z = first - 1; z <= end; ++z)
			{
				CellVertex& cell = cells[getIndex(x, y, z, size)];
				cell.owner = config.nodeKey;
				cell.stride = stride;
				const TerrainInt3 point = config.sampleOrigin + TerrainInt3(x, y, z) * stride;
				// Snap only halo cells into their actual coarse owner; interior cells stay fine.
				for (const TerrainMeshNeighbor& neighbor : config.seams.neighbors)
				{
					if (neighbor.region.containsCell(point))
					{
						cell.owner = neighbor.key;
						cell.stride = neighbor.sampleStride;
						break;
					}
				}
				// A finer incident cell owns the edge and will generate its sub-edges.
				if (cell.stride < stride)
				{
					continue;
				}
				const int step = cell.stride;
				const TerrainInt3 origin(
					static_cast<int>(std::floor(static_cast<double>(point.x) / step)) * step,
					static_cast<int>(std::floor(static_cast<double>(point.y) / step)) * step,
					static_cast<int>(std::floor(static_cast<double>(point.z) / step)) * step);
				const std::array<int, 4> key = { origin.x, origin.y, origin.z, step };
				auto cached = vertices.find(key);
				if (cached != vertices.end())
				{
					cell.index = cached->second;
					continue;
				}

				// Use global sample coordinates on both sides of a seam, so the same
				// dual cell has identical positions regardless of the building chunk.
				vec3 sum(0, 0, 0);
				int count = 0;
				for (const auto& edge : edgePairs())
				{
					const TerrainInt3 p = origin + TerrainInt3(edge[0][0], edge[0][1], edge[0][2]) * step;
					const TerrainInt3 q = origin + TerrainInt3(edge[1][0], edge[1][1], edge[1][2]) * step;
					const unsigned char v = density(p), w = density(q);
					if ((v < config.isoLevel) == (w < config.isoLevel))
					{
						continue;
					}
					const float t = (static_cast<float>(config.isoLevel) - 0.5f - v) / (static_cast<float>(w) - v);
					sum += vec3(static_cast<float>(p.x) + t * (q.x - p.x),
						static_cast<float>(p.y) + t * (q.y - p.y),
						static_cast<float>(p.z) + t * (q.z - p.z));
					++count;
				}
				if (count > 0)
				{
					const vec3 center = sum / static_cast<float>(count);
					const vec3 position = config.mapOffset + center * config.blockSize;
					VertexData vertex = makeVertexData(position, map->sampleVoxel(
						static_cast<int>(std::floor(center.x)), static_cast<int>(std::floor(center.y)),
						static_cast<int>(std::floor(center.z))));
					if (config.debugLodVertexColorEnabled)
					{
						vertex.m_color = step > stride ? vec4(1, 1, 0, 1)
							: applyLodCheckerboard(debugLodColor(config.debugLodPower), config);
					}
					cell.index = static_cast<int>(mesh->getVerticesSize());
					mesh->addVertex(vertex);
				}
				vertices.emplace(key, cell.index);
			}
		}
	}

	const int offsets[3][4][3] = {
		{ {0,-1,-1}, {0,0,-1}, {0,0,0}, {0,-1,0} },
		{ {-1,0,-1}, {0,0,-1}, {0,0,0}, {-1,0,0} },
		{ {-1,-1,0}, {0,-1,0}, {0,0,0}, {-1,0,0} }
	};
	for (int x = first; x <= end; ++x)
	{
		for (int y = first; y <= end; ++y)
		{
			for (int z = first; z <= end; ++z)
			{
				const int local[3] = { x, y, z };
				const bool inside = getValue(srcData, size, x, y, z) < config.isoLevel;
				for (int axis = 0; axis < 3; ++axis)
				{
					if (local[axis] == end)
					{
						continue;
					}
					int next[3] = { x, y, z };
					++next[axis];
					if (inside == (getValue(srcData, size, next[0], next[1], next[2]) < config.isoLevel))
					{
						continue;
					}
					int indices[4];
					bool owned = true;
					for (int i = 0; i < 4; ++i)
					{
						const CellVertex& cell = cells[getIndex(x + offsets[axis][i][0],
							y + offsets[axis][i][1], z + offsets[axis][i][2], size)];
						indices[i] = cell.index;
						// The finest incident leaf owns this primal edge. Equal levels
						// use a stable key order, including at chunk edges and corners.
						if (cell.stride < stride || (cell.stride == stride && cell.owner < config.nodeKey))
						{
							owned = false;
						}
					}
					if (owned)
					{
						addQuad(mesh, indices[0], indices[1], indices[2], indices[3], axis == 1 ? inside : !inside);
					}
				}
			}
		}
	}
	mesh->caclNormals();
}

} // namespace tzw
