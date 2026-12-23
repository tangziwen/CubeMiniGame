#pragma once

#include "BuilderPicking.h"
#include <string>

namespace tzw {

class ScenerySystem;

struct BulldozerTarget : BuilderPicking::WorldHit
{
	static BulldozerTarget pick(vec2 screenPos, int context);
	static BulldozerTarget resolve(BuilderPicking::WorldHit hit, const ScenerySystem* system, int context);
	std::string label() const;
	bool demolish() const;
};

} // namespace tzw
