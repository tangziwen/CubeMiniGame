#include "BulldozerTarget.h"

#include "CubeGame/BuildingSystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/Rail/RailSystem.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "Scene/ScenePickingSystem.h"

namespace tzw {

BulldozerTarget BulldozerTarget::pick(vec2 screenPos)
{
	BulldozerTarget target;
	Ray ray;
	float distance;
	if (!ScenePickingSystem::makeScreenRay(screenPos, ray, &distance))
		return target;
	auto world = GameWorld::shared();
	vec3 surface;
	if (auto terrain = world->getTerrainEditSystem())
	{
		if (terrain->raycast(ray.origin(), ray.direction(), distance, surface))
			distance = surface.distance(ray.origin()) + 0.05f;
	}
	if (auto rail = world->railSystem())
	{
		target.track = rail->pickTrack(ray, distance);
		rail->pickInspectTarget(ray, target.railObject, distance);
	}
	if (auto* vegetation = world->vegetation())
		target.plant = vegetation->pick(ray, distance);
	target.part = BuildingSystem::shared()->pickPart(ray, distance);
	return target;
}

std::string BulldozerTarget::label() const
{
	if (part)
		return u8"拆除零件 " + part->getName();
	if (plant.index >= 0)
		return plant.kind == PlantKind::Tree ? u8"移除树木" : u8"移除草丛";
	switch (railObject.kind)
	{
	case RailInspectTargetKind::Train:
		return u8"移除列车 #" + std::to_string(railObject.trainId);
	case RailInspectTargetKind::Station:
		return u8"拆除站点 #" + std::to_string(railObject.stationId);
	case RailInspectTargetKind::RoutePoint:
		return u8"拆除路点 #" + std::to_string(railObject.routePointId);
	default:
		if (track != InvalidRailSegmentId)
			return u8"拆除轨道及其附属站点和路点 #" + std::to_string(track);
		return {};
	}
}

bool BulldozerTarget::demolish() const
{
	if (part)
	{
		BuildingSystem::shared()->removePart(part);
		return true;
	}
	if (plant.index >= 0)
	{
		auto* vegetation = GameWorld::shared()->vegetation();
		return vegetation && vegetation->remove(plant);
	}
	auto rail = GameWorld::shared()->railSystem();
	if (!rail)
		return false;
	if (railObject.isValid())
		return rail->deleteObject(railObject);
	return track != InvalidRailSegmentId && rail->deleteTrack(track);
}

} // namespace tzw
