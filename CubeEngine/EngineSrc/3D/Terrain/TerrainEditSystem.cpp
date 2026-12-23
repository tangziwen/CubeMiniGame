#include "TerrainEditSystem.h"

#include "GameMap.h"
#include "TerrainOctree.h"
#include "TerrainMeshCache.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace tzw {

namespace
{
	constexpr float kIsoLevel = 127.5f;
	constexpr float kOutsideDensity = 255.0f;

	float lerpDensity(float a, float b, float t)
	{
		return a + (b - a) * t;
	}

	float sampleDensityOrOutside(GameMap* map, int x, int y, int z)
	{
		if (!map || !map->isVoxelInDomain(x, y, z))
		{
			return kOutsideDensity;
		}
		return static_cast<float>(map->sampleVoxelDensity(x, y, z));
	}

	float sampleDensityTrilinear(GameMap* map, const vec3& voxelPos)
	{
		const int x0 = static_cast<int>(std::floor(voxelPos.x));
		const int y0 = static_cast<int>(std::floor(voxelPos.y));
		const int z0 = static_cast<int>(std::floor(voxelPos.z));
		const int x1 = x0 + 1;
		const int y1 = y0 + 1;
		const int z1 = z0 + 1;
		const float tx = voxelPos.x - static_cast<float>(x0);
		const float ty = voxelPos.y - static_cast<float>(y0);
		const float tz = voxelPos.z - static_cast<float>(z0);

		const float c000 = sampleDensityOrOutside(map, x0, y0, z0);
		const float c100 = sampleDensityOrOutside(map, x1, y0, z0);
		const float c010 = sampleDensityOrOutside(map, x0, y1, z0);
		const float c110 = sampleDensityOrOutside(map, x1, y1, z0);
		const float c001 = sampleDensityOrOutside(map, x0, y0, z1);
		const float c101 = sampleDensityOrOutside(map, x1, y0, z1);
		const float c011 = sampleDensityOrOutside(map, x0, y1, z1);
		const float c111 = sampleDensityOrOutside(map, x1, y1, z1);

		const float c00 = lerpDensity(c000, c100, tx);
		const float c10 = lerpDensity(c010, c110, tx);
		const float c01 = lerpDensity(c001, c101, tx);
		const float c11 = lerpDensity(c011, c111, tx);
		const float c0 = lerpDensity(c00, c10, ty);
		const float c1 = lerpDensity(c01, c11, ty);
		return lerpDensity(c0, c1, tz);
	}

	void recordChange(TerrainEditResult& result, int x, int y, int z)
	{
		auto& bounds = result.affectedBounds;
		if (!result.changed)
		{
			bounds.voxelMin = vec3i(x, y, z);
			bounds.voxelMaxExclusive = vec3i(x + 1, y + 1, z + 1);
		}
		else
		{
			bounds.voxelMin.x = std::min(bounds.voxelMin.x, x);
			bounds.voxelMin.y = std::min(bounds.voxelMin.y, y);
			bounds.voxelMin.z = std::min(bounds.voxelMin.z, z);
			bounds.voxelMaxExclusive.x = std::max(bounds.voxelMaxExclusive.x, x + 1);
			bounds.voxelMaxExclusive.y = std::max(bounds.voxelMaxExclusive.y, y + 1);
			bounds.voxelMaxExclusive.z = std::max(bounds.voxelMaxExclusive.z, z + 1);
		}
		result.changed = true;
		++result.editedVoxelCount;
	}

	// Pick the upward-facing crossing nearest the cursor, including floors inside caves.
	float columnSurface(GameMap* map, int x, int z, float nearY, float reach)
	{
		float height = std::numeric_limits<float>::quiet_NaN();
		if (!map->isVoxelInDomain(x, 0, z))
		{
			return height;
		}
		const int low = std::max(0, static_cast<int>(std::floor(nearY - reach)));
		const int high = std::min(map->heightVoxels(), static_cast<int>(std::ceil(nearY + reach)));
		float closest = reach;
		float below = map->sampleVoxelDensity(x, low, z);
		for (int y = low; y < high; ++y)
		{
			const float above = map->sampleVoxelDensity(x, y + 1, z);
			if (below < kIsoLevel && above > kIsoLevel)
			{
				const float crossing = y + (kIsoLevel - below) / (above - below);
				const float distance = std::abs(crossing - nearY);
				if (distance <= closest)
				{
					closest = distance;
					height = crossing;
				}
			}
			below = above;
		}
		return height;
	}

}

TerrainEditSystem::TerrainEditSystem()
	: m_revision(0)
{
}

void TerrainEditSystem::bind(GameMap* map, TerrainOctree* octree, TerrainMeshCache* cache)
{
	m_map = map;
	m_octree = octree;
	m_cache = cache;
}

int TerrainEditSystem::currentRevision() const
{
	return m_revision;
}

TerrainEditResult TerrainEditSystem::apply(const TerrainEditOperation& operation)
{
	if (!m_map)
	{
		return TerrainEditResult();
	}
	return applyInternal(operation);
}

TerrainEditResult TerrainEditSystem::deformSphere(vec3 centerWorld, float radiusWorld, float value)
{
	TerrainEditOperation op;
	op.mode = TerrainEditMode::AddDensity;
	op.shape = TerrainEditShape::Sphere;
	op.centerWorld = centerWorld;
	op.radiusWorld = radiusWorld;
	op.densityValue = value;
	op.additive = true;
	return apply(op);
}

TerrainEditResult TerrainEditSystem::deformBox(vec3 centerWorld, vec3 halfExtentsWorld, float value)
{
	TerrainEditOperation op;
	op.mode = TerrainEditMode::AddDensity;
	op.shape = TerrainEditShape::Box;
	op.centerWorld = centerWorld;
	op.halfExtentsWorld = halfExtentsWorld;
	op.densityValue = value;
	op.additive = true;
	return apply(op);
}

TerrainEditResult TerrainEditSystem::paintSphere(vec3 centerWorld, float radiusWorld, int materialIndex)
{
	TerrainEditOperation op;
	op.mode = TerrainEditMode::PaintMaterial;
	op.shape = TerrainEditShape::Sphere;
	op.centerWorld = centerWorld;
	op.radiusWorld = radiusWorld;
	op.materialIndex = materialIndex;
	op.additive = true;
	return apply(op);
}

bool TerrainEditSystem::raycast(const vec3& origin, const vec3& dir, float maxDist, vec3& outHit) const
{
	if (!m_map)
		return false;

	vec3 nDir = dir;
	if (nDir.squaredLength() <= 0.000001f || maxDist <= 0.0f)
	{
		return false;
	}
	nDir.normalize();
	const vec3 mapOffset = m_map->getMapOffset();
	const float blockSize = m_map->blockSize();
	const float step = std::max(blockSize * 0.25f, 0.01f);
	auto sampleWorldDensity = [this, &mapOffset, blockSize](const vec3& worldPos)
	{
		const vec3 voxelPos = (worldPos - mapOffset) / blockSize;
		return sampleDensityTrilinear(m_map, voxelPos);
	};

	// Hover rays may point straight into the sky. Only march inside the sampled voxel domain.
	float prevDist = 0.f;
	auto clipAxis = [&](float start, float direction, float low, float high)
	{
		if (std::abs(direction) < 1.e-8f)
		{
			return start >= low && start <= high;
		}
		float a = (low - start) / direction, b = (high - start) / direction;
		if (a > b) std::swap(a, b);
		prevDist = std::max(prevDist, a);
		maxDist = std::min(maxDist, b);
		return prevDist <= maxDist;
	};
	if (!clipAxis(origin.x, nDir.x, mapOffset.x - blockSize, mapOffset.x + blockSize * m_map->widthVoxels())
		|| !clipAxis(origin.y, nDir.y, mapOffset.y - blockSize, mapOffset.y + blockSize * m_map->heightVoxels())
		|| !clipAxis(origin.z, nDir.z, mapOffset.z - blockSize, mapOffset.z + blockSize * m_map->depthVoxels()))
	{
		return false;
	}
	float prevDensity = sampleWorldDensity(origin + nDir * prevDist);
	while (prevDist < maxDist)
	{
		const float currDist = std::min(prevDist + step, maxDist);
		const vec3 currPos = origin + nDir * currDist;
		const float currDensity = sampleWorldDensity(currPos);
		if ((prevDensity >= kIsoLevel && currDensity < kIsoLevel)
			|| (prevDensity < kIsoLevel && currDensity >= kIsoLevel))
		{
			float low = prevDist;
			float high = currDist;
			for (int i = 0; i < 8; ++i)
			{
				const float mid = (low + high) * 0.5f;
				const float midDensity = sampleWorldDensity(origin + nDir * mid);
				if ((prevDensity >= kIsoLevel && midDensity >= kIsoLevel)
					|| (prevDensity < kIsoLevel && midDensity < kIsoLevel))
				{
					low = mid;
				}
				else
				{
					high = mid;
				}
			}
			outHit = origin + nDir * ((low + high) * 0.5f);
			return true;
		}

		prevDist = currDist;
		prevDensity = currDensity;
	}

	return false;
}

TerrainEditResult TerrainEditSystem::applyInternal(const TerrainEditOperation& operation)
{
	TerrainEditResult result;
	if (!m_map)
	{
		return result;
	}
	if (operation.shape == TerrainEditShape::Sphere && operation.radiusWorld <= 0.0f)
	{
		return result;
	}
	if (operation.shape == TerrainEditShape::Box
		&& (operation.halfExtentsWorld.x < 0.0f || operation.halfExtentsWorld.y < 0.0f || operation.halfExtentsWorld.z < 0.0f))
	{
		return result;
	}

	const vec3 mapOffset = m_map->getMapOffset();
	const float blockSize = m_map->blockSize();

	TerrainEditBounds bounds;
	if (operation.shape == TerrainEditShape::Box)
	{
		bounds.voxelMin.x = static_cast<int>(std::ceil((operation.centerWorld.x - operation.halfExtentsWorld.x - mapOffset.x) / blockSize));
		bounds.voxelMin.y = static_cast<int>(std::ceil((operation.centerWorld.y - operation.halfExtentsWorld.y - mapOffset.y) / blockSize));
		bounds.voxelMin.z = static_cast<int>(std::ceil((operation.centerWorld.z - operation.halfExtentsWorld.z - mapOffset.z) / blockSize));
		bounds.voxelMaxExclusive.x = static_cast<int>(std::floor((operation.centerWorld.x + operation.halfExtentsWorld.x - mapOffset.x) / blockSize)) + 1;
		bounds.voxelMaxExclusive.y = static_cast<int>(std::floor((operation.centerWorld.y + operation.halfExtentsWorld.y - mapOffset.y) / blockSize)) + 1;
		bounds.voxelMaxExclusive.z = static_cast<int>(std::floor((operation.centerWorld.z + operation.halfExtentsWorld.z - mapOffset.z) / blockSize)) + 1;
	}
	else // Sphere
	{
		const float vx = (operation.centerWorld.x - mapOffset.x) / blockSize;
		const float vy = (operation.centerWorld.y - mapOffset.y) / blockSize;
		const float vz = (operation.centerWorld.z - mapOffset.z) / blockSize;
		const int centerX = static_cast<int>(std::floor(vx));
		const int centerY = static_cast<int>(std::floor(vy));
		const int centerZ = static_cast<int>(std::floor(vz));
		const int searchSize = static_cast<int>(std::ceil(operation.radiusWorld / blockSize)) + 1;
		bounds.voxelMin = vec3i(centerX - searchSize, centerY - searchSize, centerZ - searchSize);
		bounds.voxelMaxExclusive = vec3i(centerX + searchSize + 1, centerY + searchSize + 1, centerZ + searchSize + 1);
	}

	for (int x = std::max(0, bounds.voxelMin.x); x < std::min(bounds.voxelMaxExclusive.x, m_map->widthVoxels()); ++x)
	{
		for (int y = std::max(0, bounds.voxelMin.y); y < std::min(bounds.voxelMaxExclusive.y, m_map->heightVoxels()); ++y)
		{
			for (int z = std::max(0, bounds.voxelMin.z); z < std::min(bounds.voxelMaxExclusive.z, m_map->depthVoxels()); ++z)
			{
				float falloff = 1.0f;
				if (operation.shape == TerrainEditShape::Sphere)
				{
					const vec3 world = mapOffset + vec3(x, y, z) * blockSize;
					const float distance = world.distance(operation.centerWorld);
					if (distance > operation.radiusWorld)
					{
						continue;
					}
					falloff -= distance / operation.radiusWorld;
				}
				bool changed;
				if (operation.mode == TerrainEditMode::PaintMaterial)
				{
					changed = m_map->writeVoxelMaterial(x, y, z, operation.materialIndex);
				}
				else
				{
					int density = static_cast<int>(std::round(operation.densityValue * falloff));
					if (operation.mode == TerrainEditMode::AddDensity)
					{
						density = m_map->sampleVoxelDensity(x, y, z) + static_cast<int>(operation.densityValue * falloff * 128.0f);
					}
					changed = m_map->writeVoxelDensity(x, y, z, static_cast<unsigned char>(std::clamp(density, 0, 255)));
				}
				if (changed)
				{
					recordChange(result, x, y, z);
				}
			}
		}
	}
	finishEdit(result, operation.mode != TerrainEditMode::PaintMaterial);
	return result;
}

void TerrainEditSystem::finishEdit(TerrainEditResult& result, bool densityChanged)
{
	if (!result.changed)
	{
		return;
	}
	result.revision = ++m_revision;
	if (m_octree)
	{
		result.dirtiedNodeCount = m_octree->markDirtyInBounds(result.affectedBounds);
		if (m_cache)
		{
			m_cache->invalidateInBounds(result.affectedBounds, m_octree->config(), densityChanged);
		}
	}
}

bool TerrainEditSystem::surfaceHeightNear(vec3 position, float reach, float& height) const
{
	if (!m_map)
	{
		return false;
	}
	const float step = m_map->blockSize();
	const vec3 p = (position - m_map->getMapOffset()) / step;
	const int x = static_cast<int>(std::floor(p.x)), z = static_cast<int>(std::floor(p.z));
	const float tx = p.x - x, tz = p.z - z;
	const float range = reach / step + 2;
	// A missing surface returns NaN. Only sample columns with nonzero weight.
	auto rowHeight = [&](int row)
	{
		const float a = columnSurface(m_map, x, row, p.y, range);
		return tx == 0.f ? a : lerpDensity(a, columnSurface(m_map, x + 1, row, p.y, range), tx);
	};
	const float first = rowHeight(z);
	const float surface = tz == 0.f ? first : lerpDensity(first, rowHeight(z + 1), tz);
	if (!std::isfinite(surface))
	{
		return false;
	}
	height = m_map->getMapOffset().y + step * surface;
	return true;
}

TerrainEditResult TerrainEditSystem::applySurfaceBrush(const TerrainSurfaceBrush& brush)
{
	TerrainEditResult result;
	bool densityChanged = false;
	if (!m_map || brush.radius <= 0 || (brush.tool != TerrainSurfaceTool::Paint && brush.strength <= 0))
	{
		return result;
	}
	const float step = m_map->blockSize();
	const vec3 offset = m_map->getMapOffset();
	const vec3 center = (brush.centerWorld - offset) / step;
	const float radius = brush.radius / step;
	const int minX = std::max(0, static_cast<int>(std::ceil(center.x - radius)));
	const int maxX = std::min(m_map->widthVoxels() - 1, static_cast<int>(std::floor(center.x + radius)));
	const int minZ = std::max(0, static_cast<int>(std::ceil(center.z - radius)));
	const int maxZ = std::min(m_map->depthVoxels() - 1, static_cast<int>(std::floor(center.z + radius)));
	if (minX > maxX || minZ > maxZ)
	{
		return result;
	}

	// Snapshot the footprint and a one-column halo before smoothing changes any neighbors.
	const int stride = maxZ - minZ + 3;
	std::vector<float> heights(static_cast<size_t>(maxX - minX + 3) * stride);
	auto heightAt = [&](int x, int z) -> float&
	{
		return heights[static_cast<size_t>(x - minX + 1) * stride + static_cast<size_t>(z - minZ + 1)];
	};
	for (int x = minX - 1; x <= maxX + 1; ++x)
	{
		for (int z = minZ - 1; z <= maxZ + 1; ++z)
		{
			heightAt(x, z) = columnSurface(m_map, x, z, center.y, radius + 2);
		}
	}
	for (int x = minX; x <= maxX; ++x)
	{
		for (int z = minZ; z <= maxZ; ++z)
		{
			const float distance = std::hypot(x - center.x, z - center.z);
			const float oldHeight = heightAt(x, z);
			if (distance > radius || !std::isfinite(oldHeight))
			{
				continue;
			}
			const int surfaceY = static_cast<int>(std::floor(oldHeight));
			if (brush.tool == TerrainSurfaceTool::Paint)
			{
				for (int y = surfaceY - 1; y <= surfaceY + 1; ++y)
				{
					if (m_map->writeVoxelMaterial(x, y, z, brush.materialIndex))
					{
						recordChange(result, x, y, z);
					}
				}
				continue;
			}
			float target = oldHeight;
			switch (brush.tool)
			{
			case TerrainSurfaceTool::Flatten:
				target = (brush.targetHeight - offset.y) / step;
				break;
			case TerrainSurfaceTool::Slope:
				target = (brush.targetHeight - offset.y) / step + (x - center.x) * brush.gradient.x
					+ (z - center.z) * brush.gradient.y;
				break;
			case TerrainSurfaceTool::Smooth:
			{
				float sum = 0;
				int count = 0;
				for (int nx = x - 1; nx <= x + 1; ++nx)
				{
					for (int nz = z - 1; nz <= z + 1; ++nz)
					{
						const float h = heightAt(nx, nz);
						if (std::isfinite(h))
						{
							sum += h;
							++count;
						}
					}
				}
				target = sum / count;
				break;
			}
			case TerrainSurfaceTool::Raise: target += 1.0f; break;
			case TerrainSurfaceTool::Lower: target -= 1.0f; break;
			default: break;
			}
			const float edge = std::clamp(brush.hardness, 0.f, 1.f);
			const float falloff = edge >= 1.f ? 1.f : std::min(1.f, (1.f - distance / radius) / (1.f - edge));
			const float weight = std::clamp(brush.strength, 0.f, 1.f) * falloff;
			const float next = std::clamp(lerpDensity(oldHeight, target, weight), 0.f, m_map->heightVoxels() - 1.f);
			if (std::abs(next - oldHeight) < 0.5f / 127.f)
			{
				continue;
			}
			const int paint = m_map->paintedMaterial(x, surfaceY, z);
			const int low = std::max(0, static_cast<int>(std::floor(std::min(oldHeight, next))) - 1);
			const int high = std::min(m_map->heightVoxels() - 1, static_cast<int>(std::ceil(std::max(oldHeight, next))) + 1);
			for (int y = low; y <= high; ++y)
			{
				const float density = std::clamp(kIsoLevel + (y - next) * 127.f, 0.f, 255.f);
				bool changed = m_map->writeVoxelDensity(x, y, z, static_cast<unsigned char>(std::round(density)));
				densityChanged |= changed;
				if (paint >= 0 && std::abs(y - next) <= 1.5f)
				{
					changed |= m_map->writeVoxelMaterial(x, y, z, paint);
				}
				if (changed)
				{
					recordChange(result, x, y, z);
				}
			}
		}
	}
	finishEdit(result, densityChanged);
	return result;
}

} // namespace tzw
