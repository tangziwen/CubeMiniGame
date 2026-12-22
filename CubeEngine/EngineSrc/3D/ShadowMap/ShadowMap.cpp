#include "ShadowMap.h"
#include "EngineSrc/Shader/ShaderMgr.h"
#include "EngineSrc/Lighting/DirectionalLight.h"
#include "EngineSrc/Scene/SceneMgr.h"
#define M_PI 3.141592653
#define ToRadian(x) (float)(((x) * M_PI / 180.0f))
#define ToDegree(x) (float)(((x) * 180.0f / M_PI))
#include <algorithm>
namespace tzw
{
	ShadowMap::ShadowMap()
	{
		m_camera = new Camera();
		m_shadowMapSize = 2048;

		if(!EngineDef::isUseVulkan)
		{
			for (int i =0; i < SHADOWMAP_CASCADE_NUM; i++)
			{
				auto shadowMap = new ShadowMapFBO();
				shadowMap->Init(m_shadowMapSize, m_shadowMapSize);
				m_shadowMapList.push_back(shadowMap);
			}
		}
	}

	ShaderProgram * ShadowMap::getProgram()
	{
		return m_program;
	}

	ShaderProgram* ShadowMap::getInstancedProgram()
	{
		return m_InstancedProgram;
	}

	void ShadowMap::calculateZList()
	{
		auto* camera = g_GetCurrScene()->defaultCamera();
		m_zlistView[0] = camera->getNear();
		m_zlistView[1] = 5.0f;
		m_zlistView[2] = 35.0f;
		m_zlistView[3] = camera->getFar();

		Matrix44 projection = camera->projection();
		Matrix44 inverseProj = projection.inverted();
		for (int i = 0; i <= SHADOWMAP_CASCADE_NUM; ++i)
		{
			vec4 depth = projection * vec4(0, 0, -m_zlistView[i], 1);
			for (int j = 0; j < 4; ++j)
			{
				vec4 corner = inverseProj * vec4((j == 0 || j == 3) ? -1.f : 1.f,
					j < 2 ? 1.f : -1.f, depth.z / depth.w, 1.f);
				m_frustumCorners[i][j] = vec3(corner.x / corner.w, corner.y / corner.w, corner.z / corner.w);
			}
		}
	}

	Matrix44 ShadowMap::getLightProjectionMatrix(int index)
	{
		return m_projectMatList[index];
	}

	float snap(float src, float tileSize)
	{
		return floor(src / tileSize) * tileSize;
	}

	void ShadowMap::calculateProjectionMatrix()
	{
		auto* scene = g_GetCurrScene();
		m_cameraTransform = scene->defaultCamera()->getTransform();
		m_camera->setPos(0, 0, 0);
		m_camera->lookAt(scene->getDirectionLight()->dir(), vec3(0, 1, 0));
		m_camera->reCache();
		m_lightView = m_camera->getViewMatrix();
		calculateZList();

		for (int i = 0; i < SHADOWMAP_CASCADE_NUM; ++i)
		{
			// Fit projections from the camera near plane. Culling uses the individual slice.
			AABB aabb;
			for (int j = 0; j < 4; ++j)
			{
				aabb.update((m_cameraTransform * vec4(m_frustumCorners[i + 1][j], 1.f)).toVec3());
				aabb.update((m_cameraTransform * vec4(m_frustumCorners[0][j], 1.f)).toVec3());
			}
			aabb.transForm(m_lightView);
			Matrix44 mat;
			auto min_val = aabb.min();
			auto max_val = aabb.max();



			//fit to scene
			float fCascadeBound = (m_frustumCorners[0][2] - m_frustumCorners[i + 1][0]).length();
			vec3 vDiagonal(fCascadeBound, fCascadeBound, fCascadeBound);
			vec3 halfVec = vec3(0.5, 0.5, 0.5);
            vec3 vBoarderOffset = ( vDiagonal - ( max_val - min_val ) ) * halfVec;
			vBoarderOffset.z = 0.0;
            // Add the offsets to the projection.
            max_val += vBoarderOffset;
            min_val -= vBoarderOffset;			

			vec2 vWorldUnitsPerTexel;
            // The world units per texel are used to snap the shadow the orthographic projection
            // to texel sized increments.  This keeps the edges of the shadows from shimmering.
            float fWorldUnitsPerTexel = fCascadeBound / (float)m_shadowMapSize;
            vWorldUnitsPerTexel = vec2( fWorldUnitsPerTexel, fWorldUnitsPerTexel);


			//snap to texel
			min_val.x = snap(min_val.x, vWorldUnitsPerTexel.x);
			min_val.y = snap(min_val.y, vWorldUnitsPerTexel.y);

			max_val.x = snap(max_val.x, vWorldUnitsPerTexel.x);
			max_val.y = snap(max_val.y, vWorldUnitsPerTexel.y);


			//look at the last 2 parameters! 
			mat.ortho(min_val.x, max_val.x, min_val.y, max_val.y, -1 * max_val.z - 50,  -1 * min_val.z);
			m_projectMatList[i] = mat;
			aabb.reset();
		}
	}

	ShadowMapFBO * ShadowMap::getFBO(int index)
	{
		return m_shadowMapList[index];
	}

	AABB ShadowMap::getPotentialRange(int index)
	{
		AABB aabb;
		for (int j = 0; j < 4; ++j)
		{
			aabb.update((m_cameraTransform * vec4(m_frustumCorners[index + 1][j], 1.f)).toVec3());
			aabb.update((m_cameraTransform * vec4(m_frustumCorners[index][j], 1.f)).toVec3());
		}
		auto theMax = aabb.max();
		auto theMin = aabb.min();

		vec3 wDiagonal = m_frustumCorners[index + 1][0] - m_frustumCorners[index][2];
		float length = wDiagonal.length() + 20.0f;//some extra distance
		wDiagonal = vec3(length, length, length);
		vec3 halfVec = vec3(0.5, 0.5, 0.5);
        vec3 vBoarderOffset = ( wDiagonal - ( theMax - theMin ) ) * halfVec;
		vBoarderOffset.z = 0.0;
        // Add the offsets to the projection.
        theMax += vBoarderOffset;
        theMin -= vBoarderOffset;

		aabb.update(theMax);
		aabb.update(theMin);

		return aabb;
	}
}
