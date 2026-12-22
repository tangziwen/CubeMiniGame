#pragma once

#include "TerrainOctreeTypes.h"
#include "TerrainRenderSet.h"
#include "TerrainLodSelector.h"
#include "TerrainMeshRequest.h"
#include <memory>

namespace tzw {

class TerrainOctree;
class TerrainMeshCache;
class TerrainSampler;
class TerrainMesher;
class TerrainDrawableSet;
class TerrainEditSystem;
class Node;
class vec3;

class TerrainRuntime
{
public:
	TerrainRuntime();
	~TerrainRuntime();

	void init(const TerrainOctreeConfig& config);
	void update(const vec3& viewerPosition, Node* sceneRoot, float deltaSeconds, const vec3* focus = nullptr);
	void clear();

	TerrainOctree* octree() const;
	TerrainMeshCache* meshCache() const;
	TerrainSampler* sampler() const;
	TerrainMesher* mesher() const;
	TerrainDrawableSet* drawableSet() const;
	TerrainEditSystem* editSystem() const;
	bool isActive() const;
	void setDebugLodVertexColorEnabled(bool enabled);
	bool isDebugLodVertexColorEnabled() const;
	void setDebugLodCheckerboardEnabled(bool enabled);
	bool isDebugLodCheckerboardEnabled() const;
	void setDebugWireframeEnabled(bool enabled);
	bool isDebugWireframeEnabled() const;
	void setLodViewerPositionFreezeEnabled(bool enabled);
	void freezeLodViewerPosition(const vec3& viewerPosition);
	void unfreezeLodViewerPosition();
	bool isLodViewerPositionFrozen() const;
	const vec3& frozenLodViewerPosition() const;
	void setViewDistance(float distance);
	float viewDistance() const;
	void setCacheUnloadMargin(float margin);
	float cacheUnloadMargin() const;
	void setCacheKeepAliveSeconds(float seconds);
	float cacheKeepAliveSeconds() const;

private:
	void resetStreaming();
	bool updateTarget(const TerrainLodContext& context);

	bool m_hasTarget = false;
	bool m_hasPendingMeshes = false;
	uint64_t m_invalidationRevision = 0;
	float m_nextEviction = 0.0f;
	TerrainLodContext m_plannedLod;
	std::vector<TerrainMeshSeamSet> m_targetSeams;
	std::unique_ptr<TerrainOctree> m_octree;
	std::unique_ptr<TerrainMeshCache> m_meshCache;
	std::unique_ptr<TerrainSampler> m_sampler;
	std::unique_ptr<TerrainMesher> m_mesher;
	std::unique_ptr<TerrainDrawableSet> m_drawableSet;
	std::unique_ptr<TerrainEditSystem> m_editSystem;
	TerrainRenderSet m_activeRenderSet;
	float m_runtimeSeconds = 0.0f;
	float m_viewDistance = 200.0f;
	float m_cacheUnloadMargin = 50.0f;
	float m_cacheKeepAliveSeconds = 5.0f;
	bool m_debugLodVertexColorEnabled = false;
	bool m_debugLodCheckerboardEnabled = true;
	bool m_debugWireframeEnabled = false;
	bool m_lodViewerPositionFrozen = false;
	bool m_hasFrozenLodViewerPosition = false;
	vec3 m_frozenLodViewerPosition;
};

} // namespace tzw
