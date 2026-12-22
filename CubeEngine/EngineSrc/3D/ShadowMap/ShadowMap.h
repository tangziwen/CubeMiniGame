#pragma once
#include "Engine/EngineDef.h"
#include "EngineSrc/Shader/ShaderProgram.h"
#include "Base/Camera.h"
#include "ShadowMapFBO.h"

#define SHADOWMAP_CASCADE_NUM 3
namespace tzw
{
	class ShadowMap : public Singleton<ShadowMap>
	{
	public:
		ShadowMap();
		ShaderProgram * getProgram();
		ShaderProgram * getInstancedProgram();
		const Matrix44& getLightViewMatrix() const { return m_lightView; }
		Matrix44 getLightProjectionMatrix(int index);
		void calculateProjectionMatrix();
		ShadowMapFBO * getFBO(int index);
		AABB getPotentialRange(int index);
		void calculateZList();
		int getShadowMapSize() const
		{
			return m_shadowMapSize;
		}

	private:
		ShaderProgram * m_program;
		ShaderProgram * m_InstancedProgram;
		Camera * m_camera;
		Matrix44 m_lightView;
		Matrix44 m_cameraTransform;
		vec3 m_frustumCorners[SHADOWMAP_CASCADE_NUM + 1][4];
		Matrix44 m_projectMatList[SHADOWMAP_CASCADE_NUM];
		std::vector<ShadowMapFBO *> m_shadowMapList;
		float m_zlistView[SHADOWMAP_CASCADE_NUM + 1]{};
		int m_shadowMapSize;
	};
}
