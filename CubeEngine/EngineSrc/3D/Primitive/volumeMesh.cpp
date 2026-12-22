#include "volumeMesh.h"
#include "../../Scene/SceneMgr.h"

namespace tzw {
SimpleMesh::SimpleMesh(VertexData * vertices, uint32_t verticesSize, const uint32_t * indices, uint32_t indicesSize)
{
	m_mesh = new Mesh();
	m_mesh->addVertices(vertices, verticesSize);
	for(int i = 0; i < indicesSize; i++)
	{
		m_mesh->addIndex(indices[i]);
	}
	m_mesh->finish();
	m_material = MaterialInstance::createFromMaterial("Color");
	setCamera(g_GetCurrScene()->defaultCamera());
	reCache();
	setIsAccpectOcTtree(false);
}

bool SimpleMesh::getIsAccpectOcTtree() const
{
	return false;
}

} // namespace tzw
