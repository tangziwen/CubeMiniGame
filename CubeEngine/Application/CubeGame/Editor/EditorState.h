#ifndef TZW_EDITOR_STATE_H
#define TZW_EDITOR_STATE_H

#include "CubeGame/LayoutVegetation.h"

namespace tzw {

enum class EditorMode
{
	None,
	PlaceObject,
	EditTerrain,
	EditRailway,
	PlaceVegetation,
	Bulldozer,
	AssignToGroup,
	MoveObject,
	DuplicateObject,
	SampleObject,

	GroupInspect,
	GroupPlaceObject,
	GroupRemovePart,
	GroupMovePart,
	GroupDuplicatePart,
	GroupSetPivot,
	GroupSamplePart,
    StationLayTrack,
    StationIncludeTrack,
};

enum class TerrainToolAction
{
	None,
	RaiseSurface,
	LowerSurface,
	Flatten,
	Smooth,
	CarveSphere,
	RaiseSphere,
	CarveBox,
	RaiseBox,
	PaintSurface,
	Slope,
	Water,
	RemoveWater,
};

enum class RailEditDomain
{
	None,
	Track,
	Point,
	Line,
	Train,
};

enum class RailTrackAction
{
	None,
	AddTrack,
	DeleteTrack,
};

enum class RailPointAction
{
	None,
	AddStation,
	DeleteStation,
	AddRoutePoint,
	DeleteRoutePoint,
};

enum class RailLineAction
{
	None,
	AddControlPoint,
	RemoveControlPoint,
};

struct RailEditorState
{
	RailEditDomain domain = RailEditDomain::None;
	RailTrackAction trackAction = RailTrackAction::None;
	RailPointAction pointAction = RailPointAction::None;
	RailLineAction lineAction = RailLineAction::None;

	bool isActive() const
	{
		return domain != RailEditDomain::None;
	}

	bool isTrackEditState() const
	{
		return domain == RailEditDomain::Track && trackAction != RailTrackAction::None;
	}

	bool isPointEditState() const
	{
		return domain == RailEditDomain::Point && pointAction != RailPointAction::None;
	}

	bool isLineControlEditState() const
	{
		return domain == RailEditDomain::Line && lineAction != RailLineAction::None;
	}
};

inline bool operator==(const RailEditorState& left, const RailEditorState& right)
{
	return left.domain == right.domain
		&& left.trackAction == right.trackAction
		&& left.pointAction == right.pointAction
		&& left.lineAction == right.lineAction;
}

inline bool operator!=(const RailEditorState& left, const RailEditorState& right)
{
	return !(left == right);
}

struct EditorState
{
	TerrainToolAction terrainAction = TerrainToolAction::None;
	RailEditorState rail;
	PlantKind plantKind = PlantKind::Tree;

	EditorMode mode() const { return m_mode; }
	bool inGroup() const { return isGroupMode(m_mode); }
	int groupId() const { return m_groupId; }
	bool canInspect() const { return m_mode == EditorMode::None || m_mode == EditorMode::GroupInspect; }
	bool isRemoving() const { return m_mode == EditorMode::Bulldozer || m_mode == EditorMode::GroupRemovePart; }
	bool isPlacing() const { return m_mode == EditorMode::PlaceObject || m_mode == EditorMode::GroupPlaceObject; }
	bool isMoving() const { return m_mode == EditorMode::MoveObject || m_mode == EditorMode::GroupMovePart; }
	bool isCopying() const { return m_mode == EditorMode::DuplicateObject || m_mode == EditorMode::GroupDuplicatePart; }
	bool isSampling() const { return m_mode == EditorMode::SampleObject || m_mode == EditorMode::GroupSamplePart; }
	bool isTransforming() const { return isMoving() || isCopying() || m_mode == EditorMode::GroupSetPivot; }
	bool isTerrainActive() const { return m_mode == EditorMode::EditTerrain && terrainAction != TerrainToolAction::None; }
	bool isRailActive() const { return (m_mode == EditorMode::EditRailway || m_mode == EditorMode::StationLayTrack) && rail.isActive(); }

	// Changing tools never crosses the world/group boundary.
	bool setMode(EditorMode next)
	{
		if (inGroup() != isGroupMode(next))
			return false;
		m_mode = next;
		terrainAction = TerrainToolAction::None;
		rail = {};
		return true;
	}

	void clear() { setMode(inGroup() ? EditorMode::GroupInspect : EditorMode::None); }

private:
	friend class SceneryEditingController;
	static bool isGroupMode(EditorMode mode)
	{
		switch (mode)
		{
		case EditorMode::GroupInspect:
		case EditorMode::GroupPlaceObject:
		case EditorMode::GroupRemovePart:
		case EditorMode::GroupMovePart:
		case EditorMode::GroupDuplicatePart:
		case EditorMode::GroupSetPivot:
		case EditorMode::GroupSamplePart:
        case EditorMode::StationLayTrack:
        case EditorMode::StationIncludeTrack:
			return true;
		default:
			return false;
		}
	}

	EditorMode m_mode = EditorMode::None;
	int m_groupId = 0;
};

} // namespace tzw

#endif // TZW_EDITOR_STATE_H
