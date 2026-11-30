#include "Thumbnail.h"
#include "3D/Model/Model.h"
#include "Rendering/FrameBuffer.h"
#include "BackEnd/RenderBackEnd.h"
#include "BackEnd/vk/DeviceTextureVK.h"
#define GLEW_STATIC
#include <GL/glew.h>

#include "Rendering/InstancingMgr.h"

namespace tzw {
	ThumbNail::ThumbNail(Drawable3D* node):m_node(node),m_isDone(false)
	{
		m_frameBufferVK = nullptr;
		initTexture();
	}

	void ThumbNail::initFrameBufferVK(DeviceRenderPassVK* renderPass)
	{
		m_frameBufferVK = new DeviceFrameBufferVK();
		m_frameBufferVK->init(1024,1024, renderPass);
		
		DeviceTexture * texture = m_frameBufferVK->getTextureList()[0];
		m_texture->setTextureId(static_cast<DeviceTexture *>(texture));
	}

	void ThumbNail::doSnapShot()
	{
		/*
		if(!EngineDef::isUseVulkan)
		{
			glDisable(GL_SCISSOR_TEST);
			glEnable(GL_DEPTH_TEST);
			glDisable(GL_ALPHA_TEST);
			RenderBackEnd::shared()->setDepthMaskWriteEnable(true);
			m_frameBuffer->bindForWriting();
			m_node->setPos(vec3(0, 0, 0));
			RenderBackEnd::shared()->setClearColor(0.5, 0.5, 0.5);
			RenderBackEnd::shared()->clear();

			auto m = Matrix44();
			m.setToIdentity();
			auto p = Matrix44();
			p.perspective(45, 1, 0.1, 50);
			auto node = Camera();
			node.setPos(0.5, 0.5, 0.5);
			node.lookAt(vec3(0, 0, 0), vec3(0, 1, 0));

			if(m_node->getDrawableFlag() & static_cast<uint32_t>(DrawableFlag::Drawable))
			{
				for (int i = 0; i < m_node->getMeshCount(); i++)
				{
					RenderCommand command(m_node->getMesh(i), m_node->getMaterial(), this, DrawPassType::GBuffer);

    				m_node->setUpCommand(command);
					m_node->setUpTransFormation(command.m_transInfo);

					command.m_transInfo.m_projectMatrix = p;
					command.m_transInfo.m_viewMatrix = node.getViewMatrix();
					Renderer::shared()->renderCommon(command);
					RenderBackEnd::shared()->setClearColor(0, 0, 0);
				}
			}
			else if(m_node->getDrawableFlag() & static_cast<uint32_t>(DrawableFlag::Instancing))
			{
				std::vector<InstanceRendereData> theList;
				std::vector<RenderCommand> cmdList;
				m_node->getCommandForInstanced(theList);
				InstancingMgr::shared()->generateSingleCommand(theList, cmdList);
				for(auto&command : cmdList){
				
					command.m_transInfo.m_projectMatrix = p;
					command.m_transInfo.m_viewMatrix = node.getViewMatrix();
					Renderer::shared()->renderCommon(command);
					RenderBackEnd::shared()->setClearColor(0, 0, 0);
				}

			}
		}
		else
		{
		
		
		
		}
		*/

	}

	void ThumbNail::getSnapShotCommand(RenderQueue * renderquue)
	{
		auto m = Matrix44();
		m.setToIdentity();
		auto p = Matrix44();
		p.perspective(45, 1, 0.1, 50);
		p.data()[5] *= -1.f;
		auto node = Camera();
		node.setPos(0.5, 0.5, 0.5);
		node.lookAt(vec3(0, 0, 0), vec3(0, 1, 0));
		renderquue->clearCommands();
		if(m_node->getDrawableFlag() & static_cast<uint32_t>(DrawableFlag::Drawable))
		{
			for (int i = 0; i < m_node->getMeshCount(); i++)
			{
				auto* mesh = m_node->getMesh(i);
                auto* model = dynamic_cast<Model*>(m_node);
                auto* slot = model ? model->getMat(mesh->getMatIndex()) : m_node->getMaterial();
                RenderCommand command(mesh, slot, this, m_node->getDrawPassMask(slot));

    			m_node->setUpCommand(command);
				m_node->setUpTransFormation(command.m_transInfo);

				command.m_transInfo.m_projectMatrix = p;
				command.m_transInfo.m_viewMatrix = node.getViewMatrix();
				renderquue->addRenderCommand(command, 0);
			}
		}
		else if(m_node->getDrawableFlag() & static_cast<uint32_t>(DrawableFlag::Instancing))
		{
			std::vector<InstanceRendereData> theList;
			m_node->getInstancedData(theList);
			std::vector<RenderCommand> cmdList;
			InstancingMgr::shared()->generateSingleCommand(DrawPassType::GBuffer, theList, cmdList);
			for(auto & command : cmdList)
			{
				MaterialInstance * mat = new MaterialInstance();
				mat->loadFromMaterial("ThumbNail");
				auto material = mat->ensureUniqueMaterial();
				material->setCullMode(RenderFlag::CullMode::Front);
				auto varList = command.getMat()->getShadingParams()->getVarList();
				mat->setVar("DiffuseMap", varList["DiffuseMap"]);
				mat->setVar("MetallicMap", varList["MetallicMap"]);
				mat->setVar("RoughnessMap", varList["RoughnessMap"]);
				mat->setVar("NormalMap", varList["NormalMap"]);
				material->setIsEnableInstanced(command.getMat()->getMaterial()->isEnableInstanced());
				mat->reload();
				command.setMat(mat);
				command.m_transInfo.m_projectMatrix = p;
				command.m_transInfo.m_viewMatrix = node.getViewMatrix();
				renderquue->addRenderCommand(command, 0);
			}
		}
	}

	Drawable3D* ThumbNail::getNode() const
	{
		return m_node;
	}

	void ThumbNail::setNode(Drawable3D* const node)
	{
		m_node = node;
	}

	bool ThumbNail::isIsDone() const
	{
		return m_isDone;
	}

	void ThumbNail::setIsDone(const bool isDone)
	{
		m_isDone = isDone;
	}

	Texture* ThumbNail::getTexture() const
	{
		return m_texture;
	}

	void ThumbNail::setTexture(Texture* const texture)
	{
		m_texture = texture;
	}

	DeviceFrameBufferVK* ThumbNail::getFrameBufferVK()
	{
		return m_frameBufferVK;
	}

	void ThumbNail::initTexture()
	{
		if(!EngineDef::isUseVulkan)
		{
			m_texture = new Texture();
			m_frameBuffer = new FrameBuffer();
			m_frameBuffer->init(1024, 1024,1,true, true);
			m_frameBuffer->gen();
			//m_texture->setTextureId(m_frameBuffer->getTexture(0));
		}else{
		
			m_texture = new Texture();

		}

		
	
	}
} // namespace tzw
