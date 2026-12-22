#include "InstancedMesh.h"
#include <iostream>
#include <assert.h>
#include "Utility/log/Log.h"
#include <array>
namespace tzw {

	InstancedMesh::InstancedMesh()
	{
		m_instanceBuf = new RenderBuffer(RenderBuffer::Type::VERTEX);
		m_instanceBuf->create();
	}

	InstancedMesh::InstancedMesh(Mesh* mesh):m_mesh(mesh)
	{
		m_instanceBuf = new RenderBuffer(RenderBuffer::Type::VERTEX);
		m_instanceBuf->create();
	}

	RenderBuffer* InstancedMesh::getInstanceBuf() const
	{
		return m_instanceBuf;
	}

	void InstancedMesh::submitInstanced(const std::vector<InstanceData>& instances)
	{
		m_instanceCount = static_cast<int>(instances.size());
		if (instances.empty()) return;
		m_instanceBuf->use();
		const size_t size = instances.size() * sizeof(InstanceData);
		// RenderBuffer copies the source synchronously and takes a non-const pointer.
		InstanceData* data = const_cast<InstanceData*>(instances.data());
		if (instances.size() > m_resverdSize)
		{
			m_resverdSize = instances.size();
			for (size_t capacity : {16, 32, 64, 128})
			{
				if (instances.size() < capacity)
				{
					m_resverdSize = capacity;
					break;
				}
			}
			m_instanceBuf->allocateAndSet(m_resverdSize * sizeof(InstanceData), data, size);
		}
		else
		{
			m_instanceBuf->copyData(data, size);
		}
	}

	int InstancedMesh::getInstanceSize()
	{
		return m_instanceCount;
	}

	InstancedMesh::~InstancedMesh()
	{
		delete m_instanceBuf;
	}

	Mesh* InstancedMesh::getMesh()
	{
		return m_mesh;
	}

	void InstancedMesh::setMesh(Mesh* mesh)
	{
		m_mesh = mesh;
	}

} // namespace tzw

