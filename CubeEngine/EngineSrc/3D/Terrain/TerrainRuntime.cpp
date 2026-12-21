#include "TerrainRuntime.h"

#include "TerrainOctree.h"
#include "TerrainMeshCache.h"
#include "TerrainSampler.h"
#include "TerrainMesher.h"
#include "TerrainDrawableSet.h"
#include "TerrainEditSystem.h"
#include "TerrainOctreeTypes.h"
#include "TerrainRenderSet.h"
#include "TerrainOctreeNode.h"
#include "../../Base/Node.h"
#include "../../Technique/MaterialPool.h"
#include "GameMap.h"

#include <algorithm>
#include <chrono>
#include <vector>

namespace tzw {

namespace
{

struct TerrainMeshBuildCandidate
{
	TerrainOctreeNode* node = nullptr;
	const TerrainMeshSeamSet* seams = nullptr;
	float distance = 0.0f;
	int sampleLodPower = 0;
};

} // namespace

TerrainRuntime::TerrainRuntime()
{
}

TerrainRuntime::~TerrainRuntime()
{
}

void TerrainRuntime::init(const TerrainOctreeConfig& config)
{
	if (!config.isValid())
	{
		return;
	}

	resetStreaming();
	m_octree = std::make_unique<TerrainOctree>(config);
	m_meshCache = std::make_unique<TerrainMeshCache>();
	m_sampler = std::make_unique<TerrainSampler>(config.domainSize);
	m_mesher = std::make_unique<TerrainMesher>();
	m_mesher->setDebugLodVertexColorEnabled(m_debugLodVertexColorEnabled);
	m_mesher->setDebugLodCheckerboardEnabled(m_debugLodCheckerboardEnabled);
	m_drawableSet = std::make_unique<TerrainDrawableSet>();
	m_editSystem = std::make_unique<TerrainEditSystem>();

	m_editSystem->bind(GameMap::shared(), m_octree.get(), m_meshCache.get());

	auto material = MaterialPool::shared()->getMaterialInstanceFromMaterial("VoxelTerrain");
	m_drawableSet->setMaterial(material);

	m_runtimeSeconds = 0.0f;
}

void TerrainRuntime::resetStreaming()
{
	m_activeRenderSet.clear();
	m_targetSeams.clear();
	m_hasTarget = false;
}

bool TerrainRuntime::updateTarget(const TerrainLodContext& context)
{
	const TerrainOctreeConfig& config = m_octree->config();
	const float moveThreshold = context.keepDistantTerrain && !m_lodViewerPositionFrozen
		? config.leafCellSize * config.blockSize * 0.25f : 0.0f;
	if (m_hasTarget
		&& m_plannedLod.keepDistantTerrain == context.keepDistantTerrain
		&& (m_plannedLod.viewerPosition - context.viewerPosition).squaredLength() <= moveThreshold * moveThreshold
		&& m_plannedLod.maxViewDistance == context.maxViewDistance
		&& !m_meshCache->stitchRequirementsChanged(*m_octree, *m_sampler, GameMap::shared(), m_runtimeSeconds))
	{
		return false;
	}
	m_octree->update(context);
	m_octree->lodSelector().updateCompatibleRenderSet(
		*m_octree, *m_meshCache, *m_sampler, GameMap::shared(), context, m_runtimeSeconds);

	const TerrainRenderSet& target = m_octree->renderSet();
	m_targetSeams.clear();
	m_targetSeams.reserve(target.size());
	for (TerrainOctreeNode* node : target.nodes())
	{
		m_targetSeams.push_back(makeTerrainMeshSeams(*m_octree, target, *node));
	}
	m_plannedLod = context;
	m_hasTarget = true;
	return true;
}

void TerrainRuntime::update(const vec3& viewerPosition, Node* sceneRoot, float deltaSeconds, const vec3* focus)
{
	if (!m_octree || !m_octree->isValid() || !sceneRoot)
	{
		return;
	}

	m_runtimeSeconds += std::max(deltaSeconds, 0.0f);

	// Orbit views need detail around the ground focus, with the eye height
	// still controlling how far to refine when zooming out.
	const vec3 anchor = focus ? vec3(focus->x, viewerPosition.y, focus->z) : viewerPosition;
	if (m_lodViewerPositionFrozen && !m_hasFrozenLodViewerPosition)
	{
		m_frozenLodViewerPosition = anchor;
		m_hasFrozenLodViewerPosition = true;
	}
	const vec3& lodViewerPosition = m_lodViewerPositionFrozen
		? m_frozenLodViewerPosition
		: anchor;
	const vec3& buildPosition = focus && !m_lodViewerPositionFrozen ? *focus : lodViewerPosition;
	TerrainLodContext lodContext;
	lodContext.viewerPosition = lodViewerPosition;
	lodContext.maxViewDistance = m_viewDistance;
	lodContext.keepDistantTerrain = focus != nullptr;
	const bool targetChanged = updateTarget(lodContext);
	const TerrainRenderSet& renderSet = m_octree->renderSet();
	const bool firstBatch = m_activeRenderSet.empty();

	// 2. Touch current render set in mesh cache
	m_meshCache->touchRenderSet(renderSet, m_runtimeSeconds);
	m_meshCache->touchRenderSet(m_activeRenderSet, m_runtimeSeconds);

	// 3. Collect and sort mesh generation candidates before spending the per-frame build budget.
	std::vector<TerrainMeshBuildCandidate> buildCandidates;
	for (size_t i = 0; i < renderSet.size(); ++i)
	{
		TerrainOctreeNode* node = renderSet.nodes()[i];
		const TerrainMeshSeamSet& seams = m_targetSeams[i];
		if (!node->isDirty() && m_meshCache->hasFreshReadyMesh(node->key(), seams))
		{
			continue;
		}

		const AABB bounds = node->region().worldAABB(m_octree->config().mapOffset, m_octree->config().blockSize);
		TerrainMeshBuildCandidate candidate;
		candidate.node = node;
		candidate.seams = &seams;
		const vec3 low = bounds.min() - buildPosition;
		const vec3 high = buildPosition - bounds.max();
		candidate.distance = std::max({0.0f, low.x, high.x})
			+ std::max({0.0f, low.y, high.y}) + std::max({0.0f, low.z, high.z});
		candidate.sampleLodPower = node->region().sampleLodPower(m_octree->config().meshCellCount);
		buildCandidates.push_back(candidate);
	}

	constexpr size_t maxBatch = 8;
	const auto batchEnd = buildCandidates.begin() + std::min(maxBatch, buildCandidates.size());
	std::partial_sort(buildCandidates.begin(), batchEnd, buildCandidates.end(),
		[](const TerrainMeshBuildCandidate& left, const TerrainMeshBuildCandidate& right)
	{
		if (left.distance != right.distance)
		{
			return left.distance < right.distance;
		}
		if (left.sampleLodPower != right.sampleLodPower)
		{
			return left.sampleLodPower < right.sampleLodPower;
		}
		return left.node->key() < right.node->key();
	});

	bool meshReady = false;
	// Empty nodes are cheap. Use spare time to drain them without making a
	// frame wait for eight expensive surface meshes after the first batch.
	const auto buildDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
	size_t syncMeshBuildsThisFrame = 0;
	for (auto it = buildCandidates.begin(); it != batchEnd; ++it)
	{
		if (!firstBatch && syncMeshBuildsThisFrame >= 2 && std::chrono::steady_clock::now() >= buildDeadline)
		{
			break;
		}

		const auto& candidate = *it;
		TerrainMeshRequest request = m_meshCache->makeRequest(
			*candidate.node, m_octree->config(), *candidate.seams);
		m_meshCache->markRequested(request);

		// First version: synchronous generation
		TerrainSampleBuffer sampleBuffer;
		if (m_sampler->sample(request, sampleBuffer))
		{
			TerrainMeshBuildResult result = m_mesher->build(request, sampleBuffer);
			if (result.state == TerrainMeshState::Ready && m_meshCache->storePending(request, std::move(result.mesh)))
			{
				candidate.node->setDirty(false);
				meshReady = true;
			}
			else
			{
				m_meshCache->markFailed(request);
			}
		}
		else
		{
			m_meshCache->markFailed(request);
		}

		++syncMeshBuildsThisFrame;
	}

	if (meshReady || targetChanged)
	{
		m_meshCache->publishReadyMeshes(renderSet, m_targetSeams, m_activeRenderSet);
	}

	// 4. Finish ready meshes on the render thread before drawables can submit commands.
	m_meshCache->finishReadyMeshesForRender(m_activeRenderSet);

	// 5. Sync drawable set with render set and mesh cache
	m_drawableSet->sync(m_activeRenderSet, *m_meshCache);
	m_meshCache->releaseRetiredMeshes();

	// 6. Attach new drawables to scene root
	for (auto& pair : m_drawableSet->drawables())
	{
		if (pair.second && !pair.second->getParent())
		{
			sceneRoot->addChild(pair.second.get());
		}
	}

	// 7. Evict unused cache entries
	m_meshCache->evictUnused(m_activeRenderSet, m_octree->config(), lodViewerPosition, m_runtimeSeconds,
		m_viewDistance + m_cacheUnloadMargin, m_cacheKeepAliveSeconds);
}

void TerrainRuntime::clear()
{
	if (m_drawableSet)
	{
		m_drawableSet->clear();
	}
	if (m_meshCache)
	{
		m_meshCache->clear();
		resetStreaming();
	}
	m_octree.reset();
	m_runtimeSeconds = 0.0f;
}

TerrainOctree* TerrainRuntime::octree() const
{
	return m_octree.get();
}

TerrainMeshCache* TerrainRuntime::meshCache() const
{
	return m_meshCache.get();
}

TerrainSampler* TerrainRuntime::sampler() const
{
	return m_sampler.get();
}

TerrainMesher* TerrainRuntime::mesher() const
{
	return m_mesher.get();
}

TerrainDrawableSet* TerrainRuntime::drawableSet() const
{
	return m_drawableSet.get();
}

TerrainEditSystem* TerrainRuntime::editSystem() const
{
	return m_editSystem.get();
}

bool TerrainRuntime::isActive() const
{
	return m_octree != nullptr && m_octree->isValid();
}

void TerrainRuntime::setDebugLodVertexColorEnabled(bool enabled)
{
	if (m_debugLodVertexColorEnabled == enabled)
	{
		return;
	}

	m_debugLodVertexColorEnabled = enabled;
	if (m_mesher)
	{
		m_mesher->setDebugLodVertexColorEnabled(enabled);
	}
	if (m_drawableSet)
	{
		m_drawableSet->clear();
	}
	if (m_meshCache)
	{
		m_meshCache->clear();
		resetStreaming();
	}
}

bool TerrainRuntime::isDebugLodVertexColorEnabled() const
{
	return m_debugLodVertexColorEnabled;
}

void TerrainRuntime::setDebugLodCheckerboardEnabled(bool enabled)
{
	if (m_debugLodCheckerboardEnabled == enabled)
	{
		return;
	}

	m_debugLodCheckerboardEnabled = enabled;
	if (m_mesher)
	{
		m_mesher->setDebugLodCheckerboardEnabled(enabled);
	}
	if (m_drawableSet)
	{
		m_drawableSet->clear();
	}
	if (m_meshCache)
	{
		m_meshCache->clear();
		resetStreaming();
	}
}

bool TerrainRuntime::isDebugLodCheckerboardEnabled() const
{
	return m_debugLodCheckerboardEnabled;
}

void TerrainRuntime::setDebugWireframeEnabled(bool enabled)
{
	if (m_debugWireframeEnabled == enabled)
	{
		return;
	}

	m_debugWireframeEnabled = enabled;
	if (m_drawableSet)
	{
		m_drawableSet->setDebugWireframeEnabled(enabled);
	}
}

bool TerrainRuntime::isDebugWireframeEnabled() const
{
	return m_debugWireframeEnabled;
}

void TerrainRuntime::setLodViewerPositionFreezeEnabled(bool enabled)
{
	if (enabled)
	{
		m_lodViewerPositionFrozen = true;
		m_hasFrozenLodViewerPosition = false;
		return;
	}
	unfreezeLodViewerPosition();
}

void TerrainRuntime::freezeLodViewerPosition(const vec3& viewerPosition)
{
	m_frozenLodViewerPosition = viewerPosition;
	m_lodViewerPositionFrozen = true;
	m_hasFrozenLodViewerPosition = true;
}

void TerrainRuntime::unfreezeLodViewerPosition()
{
	m_lodViewerPositionFrozen = false;
	m_hasFrozenLodViewerPosition = false;
}

bool TerrainRuntime::isLodViewerPositionFrozen() const
{
	return m_lodViewerPositionFrozen;
}

const vec3& TerrainRuntime::frozenLodViewerPosition() const
{
	return m_frozenLodViewerPosition;
}

void TerrainRuntime::setViewDistance(float distance)
{
	m_viewDistance = distance;
}

float TerrainRuntime::viewDistance() const
{
	return m_viewDistance;
}

void TerrainRuntime::setCacheUnloadMargin(float margin)
{
	m_cacheUnloadMargin = std::max(margin, 0.0f);
}

float TerrainRuntime::cacheUnloadMargin() const
{
	return m_cacheUnloadMargin;
}

void TerrainRuntime::setCacheKeepAliveSeconds(float seconds)
{
	m_cacheKeepAliveSeconds = std::max(seconds, 0.0f);
}

float TerrainRuntime::cacheKeepAliveSeconds() const
{
	return m_cacheKeepAliveSeconds;
}

} // namespace tzw
