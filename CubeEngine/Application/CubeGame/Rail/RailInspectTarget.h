#ifndef TZW_RAIL_INSPECT_TARGET_H
#define TZW_RAIL_INSPECT_TARGET_H

#include "RailPoint.h"
#include "RailTrain.h"

#include <cstdint>

namespace tzw {

enum class RailInspectTargetKind
{
	None,
	Train,
	Station,
	RoutePoint,
	Track,
};

constexpr uint32_t RailInspectPickCategory = 1u << 8;

struct RailInspectTarget
{
	RailInspectTargetKind kind = RailInspectTargetKind::None;
	RailTrainId trainId = InvalidRailTrainId;
	RailStationId stationId = InvalidRailStationId;
	RailRoutePointId routePointId = InvalidRailRoutePointId;

	RailSegmentId segmentId = InvalidRailSegmentId;

	static RailInspectTarget track(RailSegmentId id);
	static RailInspectTarget train(RailTrainId trainId);
	static RailInspectTarget station(RailStationId stationId);
	static RailInspectTarget routePoint(RailRoutePointId routePointId);
	bool isValid() const;
	bool equals(const RailInspectTarget& other) const;
};

} // namespace tzw

#endif // TZW_RAIL_INSPECT_TARGET_H
