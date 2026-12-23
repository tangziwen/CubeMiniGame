#include "BulldozerTarget.h"

#include "CubeGame/BuildingSystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/ScenerySystem.h"
#include "CubeGame/Rail/RailSystem.h"

namespace tzw {

BulldozerTarget BulldozerTarget::pick(vec2 screenPos, int context)
{
	return resolve(BuilderPicking::pickWorld(screenPos), GameWorld::shared()->scenery(), context);
}

BulldozerTarget BulldozerTarget::resolve(BuilderPicking::WorldHit hit, const ScenerySystem* system, int context)
{
	hit.scenery = system ? system->resolveTarget(hit.scenery, context) : 0;
	if (context && !hit.scenery)
		return {};
	return {hit};
}

std::string BulldozerTarget::label() const
{
	if (scenery)
	{
		auto* system = GameWorld::shared()->scenery();
		const auto* node = system->find(scenery);
		if (!node)
			return {};
        if (node->parent && system->childCount(node->parent) == 1)
        {
            const auto* group = system->find(node->parent);
            return u8"最后一件 · " + std::string(group->station ? u8"拆站留轨 " : u8"删除整组 ") + group->name;
        }
		if (node->station)
            return u8"拆除车站 " + node->name + u8" · 保留铁路";
        return node->isGroup() ? u8"拆除整组 " + node->name + u8" · " +
			std::to_string(system->childCount(scenery)) + u8" 件" : u8"拆除 " + node->name;
	}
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
	case RailInspectTargetKind::Track:
		return u8"拆除轨道 #" + std::to_string(railObject.segmentId) + GameWorld::shared()->railSystem()->trackImpact(railObject.segmentId);
	default:
		return {};
	}
}

bool BulldozerTarget::demolish() const
{
	if (scenery)
		return GameWorld::shared()->scenery()->remove(scenery);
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
	return rail && railObject.isValid() && rail->deleteObject(railObject);
}

} // namespace tzw
