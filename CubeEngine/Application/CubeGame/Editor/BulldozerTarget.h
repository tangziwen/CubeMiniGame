#pragma once

#include "CubeGame/Rail/RailInspectTarget.h"
#include "CubeGame/LayoutVegetation.h"
#include "Math/vec2.h"

#include <string>

namespace tzw {

class GamePart;

struct BulldozerTarget
{
	static BulldozerTarget pick(vec2 screenPos);
	std::string label() const;
	bool demolish() const;

	PlantTarget plant;
	GamePart* part = nullptr;
	RailInspectTarget railObject;
	RailSegmentId track = InvalidRailSegmentId;
};

} // namespace tzw
