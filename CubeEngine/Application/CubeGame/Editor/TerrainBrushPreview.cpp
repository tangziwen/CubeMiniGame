#include "TerrainBrushPreview.h"

#include "3D/Primitive/LinePrimitive.h"
#include "3D/Primitive/SpherePrimitive.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "Technique/MaterialPool.h"

#include <cmath>

namespace tzw {

namespace
{
constexpr int CircleSegments = 48;
}

TerrainBrushPreview* TerrainBrushPreview::find(Node* root, const char* name)
{
	return root ? static_cast<TerrainBrushPreview*>(root->getChildByName(name)) : nullptr;
}

TerrainBrushPreview* TerrainBrushPreview::ensure(Node* root, const char* name)
{
	auto* preview = find(root, name);
	if (!preview)
	{
		preview = new TerrainBrushPreview();
		preview->setName(name);
		root->addChild(preview, false);
	}
	return preview;
}

TerrainBrushPreview::TerrainBrushPreview()
{
	m_outline = new LinePrimitive();
	m_volume = new SpherePrimitive(1.f, 24);
	auto* pool = MaterialPool::shared();
	auto* material = pool->getMaterialByName("SurfaceBrushPreview");
	if (!material)
	{
		material = MaterialInstance::createFromMaterial("TerrainBrush");
		pool->addMaterial("SurfaceBrushPreview", material);
	}
	m_volume->setMaterial(material);
	m_volume->setDrawPassMask(DrawPassType::Transparent);
	for (Drawable3D* shape : {static_cast<Drawable3D*>(m_volume), static_cast<Drawable3D*>(m_outline)})
	{
		shape->setCastShadow(false);
		shape->setIsHitable(false);
		shape->setIsAccpectOcTtree(false);
		addChild(shape, false);
	}
}

void TerrainBrushPreview::updateSurfaceRing(const vec3& hit, float radius, const TerrainEditSystem& edits, bool erasing)
{
	updateBrush(erasing ? TerrainToolAction::LowerSurface : TerrainToolAction::None, hit, radius, vec3(0.f), 0.f, edits);
}

void TerrainBrushPreview::updateBrush(TerrainToolAction action, const vec3& hit, float radius,
	const vec3& halfBox, float targetHeight, const TerrainEditSystem& edits, vec2 gradient, float hardness)
{
	setIsVisible(true);
	if (action == m_lastAction && edits.currentRevision() == m_lastRevision && radius == m_lastRadius
		&& (gradient - m_lastGradient).length() < .00001f && hardness == m_lastHardness
		&& targetHeight == m_lastHeight && (hit - m_lastHit).squaredLength() < 1.e-8f
		&& (halfBox - m_lastHalfBox).squaredLength() < 1.e-8f)
	{
		return;
	}
	m_lastGradient = gradient;
	m_lastHardness = hardness;
	m_lastAction = action;
	m_lastRevision = edits.currentRevision();
	m_lastRadius = radius;
	m_lastHeight = targetHeight;
	m_lastHit = hit;
	m_lastHalfBox = halfBox;

	const bool box = action == TerrainToolAction::CarveBox || action == TerrainToolAction::RaiseBox;
	const bool sphere = action == TerrainToolAction::CarveSphere || action == TerrainToolAction::RaiseSphere;
	const bool water = action == TerrainToolAction::Water || action == TerrainToolAction::RemoveWater;
	const bool flatten = action == TerrainToolAction::Flatten || water;
	const bool slope = action == TerrainToolAction::Slope;
	const bool lowering = action == TerrainToolAction::LowerSurface || action == TerrainToolAction::CarveSphere
		|| action == TerrainToolAction::CarveBox;
	const vec3 color = action == TerrainToolAction::Water ? vec3(.12f,.62f,1.f) :
		lowering || action == TerrainToolAction::RemoveWater ? vec3(1.f, 0.52f, 0.22f) : vec3(0.2f, 0.9f, 0.85f);
	m_volume->setIsVisible(sphere || flatten);
	if (sphere || flatten)
	{
		m_volume->getMaterial()->getShadingParams()->setVar("TU_color", vec4(color, 0.28f));
		m_volume->setScale(radius, flatten ? 0.015f : radius, radius);
		m_volume->setPos(vec3(hit.x, flatten ? targetHeight : hit.y, hit.z));
	}

	m_outline->clear();
	if (box)
	{
		for (int i = 0; i < 8; ++i)
		{
			const vec3 corner = hit + vec3(i & 1 ? halfBox.x : -halfBox.x,
				i & 2 ? halfBox.y : -halfBox.y, i & 4 ? halfBox.z : -halfBox.z);
			if (!(i & 1)) m_outline->append(corner, corner + vec3(2 * halfBox.x, 0, 0), color);
			if (!(i & 2)) m_outline->append(corner, corner + vec3(0, 2 * halfBox.y, 0), color);
			if (!(i & 4)) m_outline->append(corner, corner + vec3(0, 0, 2 * halfBox.z), color);
		}
	}
	else
	{
		for (int pass = 0; pass < (hardness > 0 && hardness < 1 ? 2 : 1); ++pass)
		{
			const float r = pass ? radius * hardness : radius;
			vec3 previous;
			bool previousValid = false;
			for (int i = 0; i <= CircleSegments; ++i)
			{
				const float angle = i * 6.2831853f / CircleSegments;
				vec3 point = hit + vec3(std::cos(angle) * r, 0, std::sin(angle) * r);
				bool valid = true;
				if (flatten || slope)
				{
					point.y = targetHeight + gradient.x * (point.x - hit.x) + gradient.y * (point.z - hit.z);
					float surface;
					if (slope && edits.surfaceHeightNear(point, radius, surface))
						point.y = std::max(point.y, surface + .035f);
				}
				else if (!sphere)
				{
					valid = edits.surfaceHeightNear(point, radius, point.y);
					point.y += 0.035f;
				}
				if (valid && previousValid)
				{
					m_outline->append(previous, point, pass ? vec3(1.f,.8f,.2f) : color);
				}
				previous = point;
				previousValid = valid;
			}
		}
		if (slope && gradient.length() > .0001f)
		{
			const vec2 along = gradient.normalized() * radius;
			vec3 center(hit.x, targetHeight, hit.z);
			m_outline->append(center, center + vec3(along.x, gradient.length() * radius, along.y), {1.f,.8f,.2f});
		}
		if (flatten || slope)
		{
			m_outline->append(hit, vec3(hit.x, targetHeight, hit.z), color);
		}
	}
	const bool hasOutline = m_outline->getLineCount() > 0;
	m_outline->setIsVisible(hasOutline);
	if (hasOutline)
	{
		m_outline->initBuffer();
	}
}

} // namespace tzw
