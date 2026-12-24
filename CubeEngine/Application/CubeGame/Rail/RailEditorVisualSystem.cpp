#include "RailEditorVisualSystem.h"

#include "RailLineVisualStyle.h"
#include "EngineSrc/2D/RetainedUISystem.h"
#include "EngineSrc/3D/Primitive/CubePrimitive.h"
#include "EngineSrc/3D/Primitive/LinePrimitive.h"
#include "EngineSrc/Base/Node.h"
#include "EngineSrc/Math/vec4.h"

#include <map>
#include <string>

namespace tzw {

namespace
{
constexpr int EditorVisualRootPriority = 100;
const char* EditorUiLayerName = "overlay";
const char* EditorUiRootName = "RailEditorVisualRoot";
constexpr int EditorUiLayerPriority = 100;
const vec2 LineControlPointLabelSize(26.0f, 22.0f);
const vec4 LineControlPointTextColor = vec4::fromRGB(16, 25, 37);

WorldBillboardSprite* createEditorBillboard(Node* visualRoot, const vec2& size)
{
	auto sprite = WorldBillboardSprite::createWithColor(vec4::fromRGB(255, 255, 255), size);
	sprite->setScreenOffset(vec2(0.0f, 0.0f));
	visualRoot->addChild(sprite);
	return sprite;
}

bool stationExists(const RailStationManager& stationManager, RailStationId stationId)
{
	return stationManager.station(stationId) != nullptr;
}

bool routePointExists(const RailRoutePointManager& routePointManager, RailRoutePointId routePointId)
{
	return routePointManager.routePoint(routePointId) != nullptr;
}

using VisitRows = std::map<RailLabelLayout::Key, int>;

}

RailStationDeleteBillboard::RailStationDeleteBillboard(RailStationId stationId)
	: m_stationId(stationId)
{
}

RailStationId RailStationDeleteBillboard::stationId() const
{
	return m_stationId;
}

void RailStationDeleteBillboard::beginSync()
{
	m_isUsedThisFrame = false;
}

void RailStationDeleteBillboard::sync(Node* visualRoot, const RailNetwork& network,
	const RailAnchorManager& anchorManager, const RailStationManager& stationManager,
	const RailStation& station, const std::function<void(RailStationId)>& onClicked)
{
	ensureSprite(visualRoot);
	const RailAnchorId anchorId = stationManager.anchorForStation(station.id);
	RailAnchorSample sample = anchorManager.sampleAnchor(network, anchorId);
	if (!sample.valid)
	{
		hide();
		return;
	}

	m_isUsedThisFrame = true;
	m_sprite->setWorldAnchor(sample.position + vec3(0.0f, 0.95f, 0.0f));
	m_sprite->setColor(vec4::fromRGB(240, 80, 80));
	m_sprite->setOnBtnClicked([stationId = station.id, onClicked](Sprite*)
	{
		if (onClicked)
		{
			onClicked(stationId);
		}
	});
	m_sprite->setOwnerVisible(true);
}

void RailStationDeleteBillboard::hide()
{
	m_isUsedThisFrame = false;
	if (m_sprite)
	{
		m_sprite->setOnBtnClicked(nullptr);
		m_sprite->setOwnerVisible(false);
	}
}

bool RailStationDeleteBillboard::isUsedThisFrame() const
{
	return m_isUsedThisFrame;
}

void RailStationDeleteBillboard::ensureSprite(Node* visualRoot)
{
	if (!m_sprite && visualRoot)
	{
		m_sprite = createEditorBillboard(visualRoot, vec2(22.0f, 22.0f));
	}
}

RailRoutePointDeleteBillboard::RailRoutePointDeleteBillboard(RailRoutePointId routePointId)
	: m_routePointId(routePointId)
{
}

RailRoutePointId RailRoutePointDeleteBillboard::routePointId() const
{
	return m_routePointId;
}

void RailRoutePointDeleteBillboard::beginSync()
{
	m_isUsedThisFrame = false;
}

void RailRoutePointDeleteBillboard::sync(Node* visualRoot, const RailNetwork& network,
	const RailAnchorManager& anchorManager, const RailRoutePoint& routePoint,
	const std::function<void(RailRoutePointId)>& onClicked)
{
	ensureSprite(visualRoot);
	RailAnchorSample sample = anchorManager.sampleAnchor(network, routePoint.anchorId);
	if (!sample.valid)
	{
		hide();
		return;
	}

	m_isUsedThisFrame = true;
	m_sprite->setWorldAnchor(sample.position + vec3(0.0f, 0.82f, 0.0f));
	m_sprite->setColor(vec4::fromRGB(240, 80, 80));
	m_sprite->setOnBtnClicked([routePointId = routePoint.id, onClicked](Sprite*)
	{
		if (onClicked)
		{
			onClicked(routePointId);
		}
	});
	m_sprite->setOwnerVisible(true);
}

void RailRoutePointDeleteBillboard::hide()
{
	m_isUsedThisFrame = false;
	if (m_sprite)
	{
		m_sprite->setOnBtnClicked(nullptr);
		m_sprite->setOwnerVisible(false);
	}
}

bool RailRoutePointDeleteBillboard::isUsedThisFrame() const
{
	return m_isUsedThisFrame;
}

void RailRoutePointDeleteBillboard::ensureSprite(Node* visualRoot)
{
	if (!m_sprite && visualRoot)
	{
		m_sprite = createEditorBillboard(visualRoot, vec2(20.0f, 20.0f));
	}
}

RailLineAddStationBillboard::RailLineAddStationBillboard(RailStationId stationId)
	: m_stationId(stationId)
{
}

RailStationId RailLineAddStationBillboard::stationId() const
{
	return m_stationId;
}

void RailLineAddStationBillboard::beginSync()
{
	m_isUsedThisFrame = false;
}

void RailLineAddStationBillboard::sync(Node* visualRoot, const RailLabelPosition* label,
	const std::function<void(RailStationId)>& onClicked)
{
    if (!label)
    {
        hide();
        return;
    }
    ensureSprite(visualRoot);
    m_isUsedThisFrame = true;
    m_sprite->setWorldAnchor(label->anchor);
    m_sprite->setScreenOffset(label->action(0));
	m_sprite->setOnBtnClicked([stationId = m_stationId, onClicked](Sprite*)
	{
		if (onClicked)
		{
			onClicked(stationId);
		}
	});
	m_sprite->setOwnerVisible(true);
}

void RailLineAddStationBillboard::hide()
{
	m_isUsedThisFrame = false;
	if (m_sprite)
	{
		m_sprite->setOnBtnClicked(nullptr);
		m_sprite->setOwnerVisible(false);
	}
}

bool RailLineAddStationBillboard::isUsedThisFrame() const
{
	return m_isUsedThisFrame;
}

void RailLineAddStationBillboard::ensureSprite(Node* visualRoot)
{
	if (!m_sprite && visualRoot)
	{
		m_sprite = RailPointNameBillboard::createMarker(visualRoot, RailMarkerIcon::Add);
	}
}

RailLineAddRoutePointBillboard::RailLineAddRoutePointBillboard(RailRoutePointId routePointId)
	: m_routePointId(routePointId)
{
}

RailRoutePointId RailLineAddRoutePointBillboard::routePointId() const
{
	return m_routePointId;
}

void RailLineAddRoutePointBillboard::beginSync()
{
	m_isUsedThisFrame = false;
}

void RailLineAddRoutePointBillboard::sync(Node* visualRoot, const RailLabelPosition* label,
	const std::function<void(RailRoutePointId)>& onClicked)
{
    if (!label)
    {
        hide();
        return;
    }
    ensureSprite(visualRoot);
    m_isUsedThisFrame = true;
    m_sprite->setWorldAnchor(label->anchor);
    m_sprite->setScreenOffset(label->action(0));
	m_sprite->setOnBtnClicked([routePointId = m_routePointId, onClicked](Sprite*)
	{
		if (onClicked)
		{
			onClicked(routePointId);
		}
	});
	m_sprite->setOwnerVisible(true);
}

void RailLineAddRoutePointBillboard::hide()
{
	m_isUsedThisFrame = false;
	if (m_sprite)
	{
		m_sprite->setOnBtnClicked(nullptr);
		m_sprite->setOwnerVisible(false);
	}
}

bool RailLineAddRoutePointBillboard::isUsedThisFrame() const
{
	return m_isUsedThisFrame;
}

void RailLineAddRoutePointBillboard::ensureSprite(Node* visualRoot)
{
	if (!m_sprite && visualRoot)
	{
		m_sprite = RailPointNameBillboard::createMarker(visualRoot, RailMarkerIcon::Add);
	}
}

void RailLineRemoveControlPointBillboard::sync(Node* visualRoot, int controlPointIndex,
    const RailLabelPosition* label, int row, const std::function<void(int)>& onClicked)
{
    if (!label)
    {
        hide();
        return;
    }
    ensureSprite(visualRoot);
    m_isUsedThisFrame = true;
    m_sprite->setWorldAnchor(label->anchor);
    m_sprite->setScreenOffset(label->action(row));
	m_sprite->setOnBtnClicked([controlPointIndex, onClicked](Sprite*)
	{
		if (onClicked)
		{
			onClicked(controlPointIndex);
		}
	});
	m_sprite->setOwnerVisible(true);
}

void RailLineRemoveControlPointBillboard::hide()
{
	m_isUsedThisFrame = false;
	if (m_sprite)
	{
		m_sprite->setOnBtnClicked(nullptr);
		m_sprite->setOwnerVisible(false);
	}
}

void RailLineRemoveControlPointBillboard::beginSync()
{
	m_isUsedThisFrame = false;
}

bool RailLineRemoveControlPointBillboard::isUsedThisFrame() const
{
	return m_isUsedThisFrame;
}

void RailLineRemoveControlPointBillboard::ensureSprite(Node* visualRoot)
{
	if (!m_sprite && visualRoot)
	{
		m_sprite = RailPointNameBillboard::createMarker(visualRoot, RailMarkerIcon::Remove);
	}
}

void RailEditorVisualSystem::prepare(Node* sceneRoot)
{
	ensureVisualRoot(sceneRoot);
}

void RailEditorVisualSystem::clear()
{
	m_linePreviewVisual.clear();
	m_lineOverviewVisual.clear();
	m_nodeVisuals.clear();
	m_trackPreviewSleeperVisuals.clear();
	m_pendingAnchorVisual = nullptr;
	m_trackPreviewVisual = nullptr;
	m_stationDeleteBillboards.clear();
	m_routePointDeleteBillboards.clear();
	m_lineAddStationBillboards.clear();
	m_lineAddRoutePointBillboards.clear();
	m_lineRemoveControlPointBillboards.clear();
	m_lineControlPointLabels.clear();
	if (m_visualRoot)
	{
		if (m_visualRoot->getParent())
		{
			m_visualRoot->removeFromParent();
		}
		delete m_visualRoot;
		m_visualRoot = nullptr;
	}
	if (m_uiRoot)
	{
		if (m_uiRoot->getParent())
		{
			m_uiRoot->removeFromParent();
		}
		delete m_uiRoot;
		m_uiRoot = nullptr;
	}
}

void RailEditorVisualSystem::showTrackAddPreview(const RailNetwork& network, const RailBuildTool& buildTool,
	const RailConfig& config, PlacementMode placementMode)
{
	syncNodeVisuals(network, buildTool, config, true, false);
	syncTrackPreview(buildTool, config, placementMode, true);
	hideBillboards();
}

void RailEditorVisualSystem::showTrackDeleteHints(const RailNetwork& network, const RailConfig& config)
{
	RailBuildTool emptyBuildTool;
	syncNodeVisuals(network, emptyBuildTool, config, true, false);
	hideTrackPreview();
	hideBillboards();
}

void RailEditorVisualSystem::showStationBillboards(const RailNetwork& network,
	const RailAnchorManager& anchorManager, const RailStationManager& stationManager, bool deleteMode,
	const std::function<void(RailStationId)>& onClicked)
{
	if (!m_uiRoot)
	{
		return;
	}
	hideNodeVisuals();
	hideTrackPreview();
	hideRoutePointDeleteBillboards();
	hideLineAddBillboards();
	hideLineRemoveControlPointBillboards();
	beginStationDeleteBillboardSync();

	if (deleteMode)
	{
		for (const RailStation& station : stationManager.stations())
		{
			ensureStationDeleteBillboard(station.id).sync(m_uiRoot, network, anchorManager,
				stationManager, station, onClicked);
		}
	}

	hideUnusedStationDeleteBillboards(stationManager);
}

void RailEditorVisualSystem::showRoutePointBillboards(const RailNetwork& network,
	const RailAnchorManager& anchorManager, const RailRoutePointManager& routePointManager, bool deleteMode,
	const std::function<void(RailRoutePointId)>& onClicked)
{
	if (!m_uiRoot)
	{
		return;
	}
	hideNodeVisuals();
	hideTrackPreview();
	hideStationDeleteBillboards();
	hideLineAddBillboards();
	hideLineRemoveControlPointBillboards();
	beginRoutePointDeleteBillboardSync();

	if (deleteMode)
	{
		for (const RailRoutePoint& routePoint : routePointManager.routePoints())
		{
			ensureRoutePointDeleteBillboard(routePoint.id).sync(m_uiRoot, network, anchorManager,
				routePoint, onClicked);
		}
	}

	hideUnusedRoutePointDeleteBillboards(routePointManager);
}

void RailEditorVisualSystem::showLineAddControlBillboards(const RailLabelLayout& labels,
	const RailStationManager& stationManager,
	const RailRoutePointManager& routePointManager, const RailLine* selectedLine,
	const std::function<void(RailStationId)>& onStationClicked,
	const std::function<void(RailRoutePointId)>& onRoutePointClicked)
{
	if (!m_uiRoot)
	{
		return;
	}
	hideNodeVisuals();
	hideTrackPreview();
	hideStationDeleteBillboards();
	hideRoutePointDeleteBillboards();
	hideLineRemoveControlPointBillboards();
	beginLineAddBillboardSync();

	const auto* last = selectedLine && !selectedLine->controlPoints.empty() ? &selectedLine->controlPoints.back() : nullptr;
	for (const RailStation& station : stationManager.stations())
	{
		if (last && last->kind == RailLineControlPointKind::Station && last->stationId == station.id)
		{
			continue;
		}
		ensureLineAddStationBillboard(station.id).sync(m_uiRoot,
            labels.find({RailLineControlPointKind::Station, station.id}), onStationClicked);
	}
	for (const RailRoutePoint& routePoint : routePointManager.routePoints())
	{
		if (last && last->kind == RailLineControlPointKind::RoutePoint && last->routePointId == routePoint.id)
		{
			continue;
		}
		ensureLineAddRoutePointBillboard(routePoint.id).sync(m_uiRoot,
            labels.find({RailLineControlPointKind::RoutePoint, routePoint.id}), onRoutePointClicked);
	}
	hideUnusedLineAddBillboards(stationManager, routePointManager);
}

void RailEditorVisualSystem::showLineRemoveControlBillboards(const RailLabelLayout& labels,
	const RailLine* line,
	const std::function<void(int)>& onControlPointClicked)
{
	if (!m_uiRoot)
	{
		return;
	}
	hideNodeVisuals();
	hideTrackPreview();
	hideStationDeleteBillboards();
	hideRoutePointDeleteBillboards();
	hideLineAddBillboards();
	beginLineRemoveBillboardSync();
	VisitRows rows;

	const int controlPointCount = line ? static_cast<int>(line->controlPoints.size()) : 0;
	while (static_cast<int>(m_lineRemoveControlPointBillboards.size()) < controlPointCount)
	{
		m_lineRemoveControlPointBillboards.emplace_back();
	}

	for (int i = 0; i < static_cast<int>(m_lineRemoveControlPointBillboards.size()); ++i)
	{
		if (i < controlPointCount)
		{
			const auto id = RailLabelLayout::key(line->controlPoints[i]);
            m_lineRemoveControlPointBillboards[i].sync(m_uiRoot, i, labels.find(id), rows[id]++, onControlPointClicked);
		}
		else
		{
			m_lineRemoveControlPointBillboards[i].hide();
		}
	}
	hideUnusedLineRemoveControlPointBillboards();
}

void RailEditorVisualSystem::hideInteractionVisuals()
{
	hideNodeVisuals();
	hideTrackPreview();
	hideBillboards();
}

void RailEditorVisualSystem::showLineOverview(Node* sceneRoot, const RailNetwork& network,
	const RailLineManager& lineManager, RailLineId selectedLineId)
{
	m_lineOverviewVisual.showOverview(sceneRoot, network, lineManager, selectedLineId);
}

void RailEditorVisualSystem::clearLineOverview()
{
	m_lineOverviewVisual.clear();
}

void RailEditorVisualSystem::showLinePreview(Node* sceneRoot, const RailNetwork& network, const RailLine* line)
{
	m_linePreviewVisual.show(sceneRoot, network, line);
}

void RailEditorVisualSystem::clearLinePreview()
{
	m_linePreviewVisual.clear();
}

void RailEditorVisualSystem::showSelectedLineControlPointLabels(const RailLabelLayout& labels, const RailLine* line)
{
	if (!m_uiRoot)
	{
		return;
	}

	const int controlPointCount = line ? static_cast<int>(line->controlPoints.size()) : 0;
	while (static_cast<int>(m_lineControlPointLabels.size()) < controlPointCount)
	{
		m_lineControlPointLabels.emplace_back();
	}

	VisitRows rows;
	const vec4 backgroundColor = line ? railLineSelectedColor(line->id) : vec4::fromRGB(45, 55, 65, 230);
	for (int i = 0; i < static_cast<int>(m_lineControlPointLabels.size()); ++i)
	{
		if (i >= controlPointCount)
		{
			m_lineControlPointLabels[i].hide();
			continue;
		}

        const auto id = RailLabelLayout::key(line->controlPoints[i]);
        const auto* label = labels.find(id);
        if (!label)
        {
            m_lineControlPointLabels[i].hide();
            continue;
        }

        m_lineControlPointLabels[i].sync(m_uiRoot, label->anchor, label->row(rows[id]++),
			std::to_string(i + 1), backgroundColor, LineControlPointTextColor, LineControlPointLabelSize);
	}
}

void RailEditorVisualSystem::hideSelectedLineControlPointLabels()
{
	hideLineControlPointLabels();
}

void RailEditorVisualSystem::hideAll()
{
	hideInteractionVisuals();
	clearLinePreview();
	clearLineOverview();
	hideLineControlPointLabels();
}

void RailEditorVisualSystem::ensureVisualRoot(Node* sceneRoot)
{
	if (!sceneRoot)
	{
		return;
	}
	if (!m_visualRoot)
	{
		m_visualRoot = new Node();
		m_visualRoot->setName("RailEditorWorldVisualRoot");
		m_visualRoot->setLocalPriority(EditorVisualRootPriority);
	}
	if (!m_visualRoot->getParent())
	{
		sceneRoot->addChild(m_visualRoot);
	}
	if (!m_uiRoot)
	{
		m_uiRoot = new Node();
		m_uiRoot->setName(EditorUiRootName);
	}
	if (!m_uiRoot->getParent())
	{
		RetainedUISystem::shared()->addToLayer(EditorUiLayerName, EditorUiLayerPriority, m_uiRoot);
	}
}

void RailEditorVisualSystem::syncNodeVisuals(const RailNetwork& network, const RailBuildTool& buildTool,
	const RailConfig& config, bool showNodes, bool lineAddMode)
{
	if (!m_visualRoot)
	{
		return;
	}

	std::vector<RailNodeVisual> nodeVisualData;
	m_nodeMesh.build(network, config, nodeVisualData);

	while (m_nodeVisuals.size() < nodeVisualData.size())
	{
		auto nodeCube = new CubePrimitive(0.4f, 0.4f, 0.4f, true);
		nodeCube->setIsAccpectOcTtree(false);
		nodeCube->setIsHitable(false);
		m_visualRoot->addChild(nodeCube, false);
		m_nodeVisuals.push_back(nodeCube);
	}

	const RailNodeId pendingId = buildTool.pendingNodeId();
	for (size_t i = 0; i < m_nodeVisuals.size(); ++i)
	{
		CubePrimitive* nodeCube = m_nodeVisuals[i];
		if (i >= nodeVisualData.size() || !showNodes)
		{
			nodeCube->setIsVisible(false);
			continue;
		}

		nodeCube->setIsVisible(true);
		nodeCube->setPos(nodeVisualData[i].position);
		nodeCube->setScale(vec3(1.0f, 1.0f, 1.0f));

		const RailNodeId nodeId = nodeVisualData[i].nodeId;
		if (nodeId == pendingId)
		{
			nodeCube->setColor(vec4::fromRGB(80, 220, 80));
		}
		else if (lineAddMode)
		{
			const RailNode* node = network.node(nodeId);
			nodeCube->setColor((node && node->isConnectable) ? vec4::fromRGB(80, 220, 80) : vec4::fromRGB(220, 180, 40));
		}
		else
		{
			nodeCube->setColor(vec4::fromRGB(220, 180, 40));
		}
	}

	if (!m_pendingAnchorVisual)
	{
		m_pendingAnchorVisual = new CubePrimitive(0.44f, 0.44f, 0.44f, true);
		m_pendingAnchorVisual->setIsAccpectOcTtree(false);
		m_pendingAnchorVisual->setIsHitable(false);
		m_pendingAnchorVisual->setColor(vec4::fromRGB(80, 220, 80));
		m_visualRoot->addChild(m_pendingAnchorVisual, false);
	}

	vec3 pendingPosition;
	if (showNodes
		&& buildTool.pendingNodeId() == InvalidRailNodeId
		&& buildTool.pendingAnchorPosition(pendingPosition))
	{
		m_pendingAnchorVisual->setIsVisible(true);
		m_pendingAnchorVisual->setPos(pendingPosition + vec3(0.0f, 0.12f, 0.0f));
	}
	else
	{
		m_pendingAnchorVisual->setIsVisible(false);
	}
}

void RailEditorVisualSystem::syncTrackPreview(const RailBuildTool& buildTool, const RailConfig& config,
	PlacementMode placementMode, bool showTrackPreview)
{
	if (!showTrackPreview)
	{
		hideTrackPreview();
		return;
	}

	RailSegment previewSegment;
	if (!buildTool.buildPreviewSegment(placementMode, previewSegment))
	{
		hideTrackPreview();
		return;
	}

	showSegmentPreview(previewSegment, config, vec3(.15f,.95f,.35f), true);
}

void RailEditorVisualSystem::showSegmentPreview(const RailSegment& previewSegment, const RailConfig& config,
	vec3 color, bool sleepers)
{
	if (!m_visualRoot)
	{
		return;
	}
	if (!m_trackPreviewVisual)
	{
		m_trackPreviewVisual = new LinePrimitive();
		m_trackPreviewVisual->setIsAccpectOcTtree(false);
		m_trackPreviewVisual->setIsHitable(false);
		m_visualRoot->addChild(m_trackPreviewVisual, false);
	}

	m_trackPreviewVisual->clear();
	RailTrackVisualData previewData;
	m_trackMesh.appendSegmentVisual(previewSegment, config, previewData);
	for (const RailLineVisual& line : previewData.lines)
	{
		m_trackPreviewVisual->append(line.start + vec3(0.0f, 0.08f, 0.0f), line.end + vec3(0.0f, 0.08f, 0.0f), color);
	}

	const bool hasLines = m_trackPreviewVisual->getLineCount() > 0;
	m_trackPreviewVisual->setIsVisible(hasLines);
	if (hasLines)
	{
		m_trackPreviewVisual->initBuffer();
	}

	if (!sleepers)
		return;
	while (m_trackPreviewSleeperVisuals.size() < previewData.sleepers.size())
	{
		auto sleeper = new CubePrimitive(1.25f, 0.2f, 0.12f, true);
		sleeper->setIsAccpectOcTtree(false);
		sleeper->setIsHitable(false);
		sleeper->setColor(vec4(0.15f, 0.95f, 0.35f, 1.0f));
		m_visualRoot->addChild(sleeper, false);
		m_trackPreviewSleeperVisuals.push_back(sleeper);
	}

	for (size_t i = 0; i < m_trackPreviewSleeperVisuals.size(); ++i)
	{
		CubePrimitive* sleeper = m_trackPreviewSleeperVisuals[i];
		if (i < previewData.sleepers.size())
		{
			sleeper->setIsVisible(true);
			sleeper->setPos(previewData.sleepers[i].position + vec3(0.0f, 0.08f, 0.0f));
			sleeper->setRotateQ(previewData.sleepers[i].rotation);
		}
		else
		{
			sleeper->setIsVisible(false);
		}
	}
}

void RailEditorVisualSystem::hideTrackPreview()
{
	if (m_trackPreviewVisual)
	{
		m_trackPreviewVisual->clear();
		m_trackPreviewVisual->setIsVisible(false);
	}
	for (CubePrimitive* sleeper : m_trackPreviewSleeperVisuals)
	{
		if (sleeper)
		{
			sleeper->setIsVisible(false);
		}
	}
}

void RailEditorVisualSystem::hideNodeVisuals()
{
	for (CubePrimitive* nodeCube : m_nodeVisuals)
	{
		if (nodeCube)
		{
			nodeCube->setIsVisible(false);
		}
	}
	if (m_pendingAnchorVisual)
	{
		m_pendingAnchorVisual->setIsVisible(false);
	}
}

RailStationDeleteBillboard& RailEditorVisualSystem::ensureStationDeleteBillboard(RailStationId stationId)
{
	for (RailStationDeleteBillboard& billboard : m_stationDeleteBillboards)
	{
		if (billboard.stationId() == stationId)
		{
			return billboard;
		}
	}

	m_stationDeleteBillboards.emplace_back(stationId);
	return m_stationDeleteBillboards.back();
}

RailRoutePointDeleteBillboard& RailEditorVisualSystem::ensureRoutePointDeleteBillboard(RailRoutePointId routePointId)
{
	for (RailRoutePointDeleteBillboard& billboard : m_routePointDeleteBillboards)
	{
		if (billboard.routePointId() == routePointId)
		{
			return billboard;
		}
	}

	m_routePointDeleteBillboards.emplace_back(routePointId);
	return m_routePointDeleteBillboards.back();
}

RailLineAddStationBillboard& RailEditorVisualSystem::ensureLineAddStationBillboard(RailStationId stationId)
{
	for (RailLineAddStationBillboard& billboard : m_lineAddStationBillboards)
	{
		if (billboard.stationId() == stationId)
		{
			return billboard;
		}
	}

	m_lineAddStationBillboards.emplace_back(stationId);
	return m_lineAddStationBillboards.back();
}

RailLineAddRoutePointBillboard& RailEditorVisualSystem::ensureLineAddRoutePointBillboard(RailRoutePointId routePointId)
{
	for (RailLineAddRoutePointBillboard& billboard : m_lineAddRoutePointBillboards)
	{
		if (billboard.routePointId() == routePointId)
		{
			return billboard;
		}
	}

	m_lineAddRoutePointBillboards.emplace_back(routePointId);
	return m_lineAddRoutePointBillboards.back();
}

void RailEditorVisualSystem::beginStationDeleteBillboardSync()
{
	for (RailStationDeleteBillboard& billboard : m_stationDeleteBillboards)
	{
		billboard.beginSync();
	}
}

void RailEditorVisualSystem::beginRoutePointDeleteBillboardSync()
{
	for (RailRoutePointDeleteBillboard& billboard : m_routePointDeleteBillboards)
	{
		billboard.beginSync();
	}
}

void RailEditorVisualSystem::beginLineAddBillboardSync()
{
	for (RailLineAddStationBillboard& billboard : m_lineAddStationBillboards)
	{
		billboard.beginSync();
	}
	for (RailLineAddRoutePointBillboard& billboard : m_lineAddRoutePointBillboards)
	{
		billboard.beginSync();
	}
}

void RailEditorVisualSystem::beginLineRemoveBillboardSync()
{
	for (RailLineRemoveControlPointBillboard& billboard : m_lineRemoveControlPointBillboards)
	{
		billboard.beginSync();
	}
}

void RailEditorVisualSystem::hideBillboards()
{
	hideStationDeleteBillboards();
	hideRoutePointDeleteBillboards();
	hideLineAddBillboards();
	hideLineRemoveControlPointBillboards();
	hideLineControlPointLabels();
}

void RailEditorVisualSystem::hideStationDeleteBillboards()
{
	for (RailStationDeleteBillboard& billboard : m_stationDeleteBillboards)
	{
		billboard.hide();
	}
}

void RailEditorVisualSystem::hideRoutePointDeleteBillboards()
{
	for (RailRoutePointDeleteBillboard& billboard : m_routePointDeleteBillboards)
	{
		billboard.hide();
	}
}

void RailEditorVisualSystem::hideLineAddBillboards()
{
	for (RailLineAddStationBillboard& billboard : m_lineAddStationBillboards)
	{
		billboard.hide();
	}
	for (RailLineAddRoutePointBillboard& billboard : m_lineAddRoutePointBillboards)
	{
		billboard.hide();
	}
}

void RailEditorVisualSystem::hideLineRemoveControlPointBillboards()
{
	for (RailLineRemoveControlPointBillboard& billboard : m_lineRemoveControlPointBillboards)
	{
		billboard.hide();
	}
}

void RailEditorVisualSystem::hideLineControlPointLabels()
{
	for (RailLineTextBillboard& label : m_lineControlPointLabels)
	{
		label.hide();
	}
}

void RailEditorVisualSystem::hideUnusedStationDeleteBillboards(const RailStationManager& stationManager)
{
	for (RailStationDeleteBillboard& billboard : m_stationDeleteBillboards)
	{
		if (!billboard.isUsedThisFrame() || !stationExists(stationManager, billboard.stationId()))
		{
			billboard.hide();
		}
	}
}

void RailEditorVisualSystem::hideUnusedRoutePointDeleteBillboards(const RailRoutePointManager& routePointManager)
{
	for (RailRoutePointDeleteBillboard& billboard : m_routePointDeleteBillboards)
	{
		if (!billboard.isUsedThisFrame() || !routePointExists(routePointManager, billboard.routePointId()))
		{
			billboard.hide();
		}
	}
}

void RailEditorVisualSystem::hideUnusedLineAddBillboards(const RailStationManager& stationManager,
	const RailRoutePointManager& routePointManager)
{
	for (RailLineAddStationBillboard& billboard : m_lineAddStationBillboards)
	{
		if (!billboard.isUsedThisFrame() || !stationExists(stationManager, billboard.stationId()))
		{
			billboard.hide();
		}
	}
	for (RailLineAddRoutePointBillboard& billboard : m_lineAddRoutePointBillboards)
	{
		if (!billboard.isUsedThisFrame() || !routePointExists(routePointManager, billboard.routePointId()))
		{
			billboard.hide();
		}
	}
}

void RailEditorVisualSystem::hideUnusedLineRemoveControlPointBillboards()
{
	for (RailLineRemoveControlPointBillboard& billboard : m_lineRemoveControlPointBillboards)
	{
		if (!billboard.isUsedThisFrame())
		{
			billboard.hide();
		}
	}
}

} // namespace tzw
