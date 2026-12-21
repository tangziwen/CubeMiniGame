#include "DeviceRenderPassVK.h"
#include "../VkRenderBackEnd.h"
#include "DeviceTextureVK.h"
#include "DeviceFrameBufferVK.h"
#include "DeviceRenderStageVK.h"
#include "../DeviceCommandList.h"
#include "Rendering/VertexLayout.h"
#include "EngineSrc/Mesh/VertexData.h"
#include "Rendering/RenderCommand.h"
#include "BackEnd/vk/DeviceBufferVK.h"
#include "Mesh/InstancedMesh.h"
#include "DeviceMaterialVK.h"
#include "Technique/MaterialInstance.h"
#include <cstdint>
#include <stdexcept>
namespace tzw
{
    void DeviceRenderStageVK::prepare(DeviceRenderCommand* command)
    {
        m_list = dynamic_cast<DeviceCommandList*>(command);
        if (!m_list) throw std::logic_error("Vulkan stages require a DeviceCommandList");
        DeviceRenderStage::prepare(command);
    }

    void DeviceRenderStageVK::finish()
    {
    }

	void DeviceRenderStageVK::draw(RenderQueue * renderQueue, MaterialTechniqueType techniqueType)
	{
		if(renderQueue)
		{
			renderQueue->dispatch(m_selfRenderQueue, m_drawPassMask);
		}
        for(RenderCommand & a : m_selfRenderQueue->getList())
        {

            //if(a.batchType() != RenderCommand::RenderBatchType::Single) continue;
            auto* mat = a.getMat();
            auto material = mat->getMaterial();
            const auto& technique = material->getTechnique(techniqueType);

            DevicePipelineVK * currPipeLine = nullptr;
            DeviceMaterialVK * currDeviceMat = nullptr;
            // A material instance can be drawn through different techniques in future passes.
            // Keep descriptor caches separated by technique so shader-layout-specific bindings do not collide.
            std::string deviceMaterialKey = std::to_string(reinterpret_cast<uintptr_t>(mat)) + "|" + materialTechniqueTypeToString(techniqueType)
                + "|" + std::to_string(reinterpret_cast<uintptr_t>(technique.m_program));
            auto deviceMatIter = m_deviceMaterialPool.find(deviceMaterialKey);
            if (deviceMatIter == m_deviceMaterialPool.end())
            {
                auto deviceMaterial = new DeviceMaterialVK();
                deviceMaterial->init(mat, techniqueType);
                m_deviceMaterialPool[deviceMaterialKey] = deviceMaterial;
                currDeviceMat = deviceMaterial;
            }
            else
            {
                currDeviceMat = static_cast<DeviceMaterialVK *>(deviceMatIter->second);
            }

            // Pipeline compatibility is derived from the resolved technique state for this pass.
            // Do not key only by MaterialInstance: the same instance may use different shaders/states per technique.
            auto iter = m_pipelinePool.find(technique.getFullDescriptionStr());
            if(iter == m_pipelinePool.end())
            {
                VertexLayout vertexInput;
                vertexInput.stride = sizeof(VertexData);
                vertexInput.attributes.push_back({VertexAttributeFormat::Float3, offsetof(VertexData, m_pos)});
                vertexInput.attributes.push_back({VertexAttributeFormat::Float4, offsetof(VertexData, m_color)});
                vertexInput.attributes.push_back({VertexAttributeFormat::Float2, offsetof(VertexData, m_texCoord)});
                vertexInput.attributes.push_back({VertexAttributeFormat::Float3, offsetof(VertexData, m_normal)});
                vertexInput.attributes.push_back({VertexAttributeFormat::Float3, offsetof(VertexData, m_tangent)});

                //use for terrain
                vertexInput.attributes.push_back({VertexAttributeFormat::Float3, offsetof(VertexData, m_matBlendFactor)});
                vertexInput.attributes.push_back({VertexAttributeFormat::UInt8x3, offsetof(VertexData, m_matIndex)});
                vertexInput.attributes.push_back({VertexAttributeFormat::Float4, offsetof(VertexData, m_overlayColor)});
                //instancing optional
                VertexLayout instanceInput;
                //instancing
                if(a.batchType() != RenderCommand::RenderBatchType::Single)
                {
                    instanceInput.stride = sizeof(InstanceData);
                    //matrix
                    instanceInput.attributes.push_back({VertexAttributeFormat::Float4, offsetof(InstanceData, transform)});
                    instanceInput.attributes.push_back({VertexAttributeFormat::Float4, offsetof(InstanceData, transform) + sizeof(float) * 4});
                    instanceInput.attributes.push_back({VertexAttributeFormat::Float4, offsetof(InstanceData, transform)+ sizeof(float) * 8});
                    instanceInput.attributes.push_back({VertexAttributeFormat::Float4, offsetof(InstanceData, transform)+ sizeof(float) * 12});

                    instanceInput.attributes.push_back({VertexAttributeFormat::Float4, offsetof(InstanceData, extraInfo.x)});
                    instanceInput.attributes.push_back({VertexAttributeFormat::Float4, offsetof(InstanceData, extraInfo2.x)});

                    currPipeLine = new DevicePipelineVK();
                    currPipeLine->init(this->getFrameBuffer()->getSize(), mat,this->getRenderPass(), vertexInput, true, instanceInput, this->getRenderPass()->getAttachmentCount()-1, techniqueType);
                }else //single draw call
                {
                    currPipeLine = new DevicePipelineVK();
                    currPipeLine->init(this->getFrameBuffer()->getSize(), mat, this->getRenderPass(), vertexInput, false, instanceInput, this->getRenderPass()->getAttachmentCount()-1, techniqueType);
                }
                m_pipelinePool[technique.getFullDescriptionStr()] = currPipeLine;
            }
            else
            {
                currPipeLine = static_cast<DevicePipelineVK*>(iter->second);
            }
            
            if(m_activeMatList.find(currDeviceMat) == m_activeMatList.end())
            {
                m_activeMatList.insert(currDeviceMat);

                //update material-wise parameter.
                currDeviceMat->setView(m_viewData, getFrameBuffer()->getSize());
                currDeviceMat->updateUniform();
                currDeviceMat->updateMaterialDescriptorSet();
            }

            //update uniform.
            DeviceRenderItem * renderItem = currPipeLine->getRenderItem(a.renderItemKey());
            DeviceDescriptor * itemDescriptorSet = renderItem->m_desc;//currPipeLine->giveItemWiseDescriptorSet();
            //DeviceDescriptor * itemDescriptorSet = currPipeLine->giveItemWiseDescriptorSet();

            
            DeviceItemBuffer itemBuf = renderItem->m_buff;//VKRenderBackEnd::shared()->getItemBufferPool()->giveMeItemBuffer(sizeof(ItemUniform));
            //DeviceItemBuffer itemBuf = VKRenderBackEnd::shared()->getItemBufferPool()->giveMeItemBuffer(sizeof(ItemUniform));
            //itemDescriptorSet->updateDescriptorByBinding(0, &itemBuf);
            itemBuf.map();
                ItemUniform uniformStruct;
                uniformStruct.wvp = a.m_transInfo.m_projectMatrix * (a.m_transInfo.m_viewMatrix  * a.m_transInfo.m_worldMatrix );
                uniformStruct.wv = a.m_transInfo.m_viewMatrix  * a.m_transInfo.m_worldMatrix;
                uniformStruct.world = a.m_transInfo.m_worldMatrix;
                uniformStruct.view = a.m_transInfo.m_viewMatrix;
                uniformStruct.projection = a.m_transInfo.m_projectMatrix;
                uniformStruct.outlineColor = a.outlineColor();
                uniformStruct.tint = a.m_transInfo.tint;
            itemBuf.copyFrom(&uniformStruct, sizeof(uniformStruct));
            itemBuf.unMap();
		    Mesh * mesh = nullptr;
            if(a.batchType() != RenderCommand::RenderBatchType::Single)
            {
                mesh = a.getInstancedMesh()->getMesh();
            }else
            {
                mesh = a.getMesh();
            }
            
            DeviceBuffer* vbo = mesh->getArrayBuf()->bufferId();
            DeviceBuffer* ibo = mesh->getIndexBuf()->bufferId();
            if (vbo && ibo)
            {
                bindPipeline(currPipeLine);
                bindVBO(vbo);
                bindIBO(ibo, false);
                DeviceDescriptor* sets[] = {currDeviceMat->getMaterialDescriptorSet(), itemDescriptorSet};
                m_list->bindDescriptors(currPipeLine, sets, 2);
                uint32_t instanceCount = 1;
                if (a.batchType() != RenderCommand::RenderBatchType::Single)
                {
                    InstancedMesh* instanced = a.getInstancedMesh();
                    m_list->append(DeviceCommandList::BindVertex{instanced->getInstanceBuf()->bufferId(), 1});
                    instanceCount = static_cast<uint32_t>(instanced->getInstanceSize());
                }
                drawElement(static_cast<uint32_t>(mesh->getIndicesSize()), instanceCount, 0, 0, 0);
            }
        }
    }

    void DeviceRenderStageVK::dispatch(unsigned int x, unsigned int y, unsigned int z)
    {
        m_list->append(DeviceCommandList::Dispatch{x, y, z});
    }

    void DeviceRenderStageVK::drawScreenQuad()
    {
        if (!m_quadIndexBuffer && !m_quadVertexBuffer) initFullScreenQuad();
        bindVBO(m_quadVertexBuffer);
        bindIBO(m_quadIndexBuffer, false);
        drawElement(6, 1, 0, 0, 0);
    }

    void DeviceRenderStageVK::drawSphere()
    {
        if (!m_sphere) initSphere();
        bindVBO(m_sphere->getArrayBuf()->bufferId());
        bindIBO(m_sphere->getIndexBuf()->bufferId(), false);
        drawElement(static_cast<uint32_t>(m_sphere->getIndicesSize()), 1, 0, 0, 0);
    }

    void DeviceRenderStageVK::bindSinglePipelineDescriptor()
    {
        DeviceDescriptor* descriptor = m_soloMaterial->getMaterialDescriptorSet();
        m_list->bindDescriptors(m_singlePipeline, &descriptor, 1);
    }

    void DeviceRenderStageVK::bindSinglePipelineDescriptor(DeviceDescriptor* extraItemDescriptor)
    {
        DeviceDescriptor* sets[] = {m_soloMaterial->getMaterialDescriptorSet(), extraItemDescriptor};
        m_list->bindDescriptors(m_singlePipeline, sets, 2);
    }

    void DeviceRenderStageVK::bindSinglePipelineDescriptorCompute()
    {
        DeviceDescriptor* descriptor = m_soloMaterial->getMaterialDescriptorSet();
        m_list->bindDescriptors(m_singlePipeline, &descriptor, 1, true);
    }

    void DeviceRenderStageVK::bindPipeline(DevicePipeline* pipeline)
    {
        m_list->append(DeviceCommandList::BindPipeline{pipeline});
    }

    void DeviceRenderStageVK::bindDescriptor(DevicePipeline* pipeline, std::vector<DeviceDescriptor*> descriptors)
    {
        m_list->bindDescriptors(pipeline, descriptors.data(), static_cast<uint32_t>(descriptors.size()));
    }

    void DeviceRenderStageVK::beginRenderPass(DeviceFrameBuffer* buffer, vec4 clearColor, vec2 clearDepthStencil)
    {
        DeviceFrameBuffer* target = buffer ? buffer : m_frameBuffer;
        m_list->append(DeviceCommandList::BeginPass{m_renderPass, target, clearColor, clearDepthStencil, m_name});
        if (m_singlePipeline)
        {
            bindPipeline(m_singlePipeline);
            m_soloMaterial->setView(m_viewData, target->getSize());
            m_soloMaterial->updateUniform();
            static_cast<DevicePipelineVK*>(m_singlePipeline)->resetItemWiseDescritporSet();
        }
    }

    void DeviceRenderStageVK::endRenderPass()
    {
        m_list->append(DeviceCommandList::EndPass{});
    }

    void DeviceRenderStageVK::beginCompute()
    {
        m_list->append(DeviceCommandList::BeginCompute{m_name});
        m_list->append(DeviceCommandList::BindPipeline{m_singlePipeline, true});
    }

    void DeviceRenderStageVK::endCompute()
    {
        m_list->append(DeviceCommandList::EndCompute{});
    }

    void DeviceRenderStageVK::createSinglePipeline(MaterialInstance* material, const VertexLayout& layout, bool dynamicScissor)
    {
        const auto& vertexInput = layout;
        VertexLayout instanceInput{};
        m_singlePipeline = VKRenderBackEnd::shared()->createPipeline_imp();
        m_singlePipeline->setDynamicState(dynamicScissor ? PIPELINE_DYNAMIC_STATE_FLAG_SCISSOR : PIPELINE_DYNAMIC_STATE_FLAG_NONE);
        int colorCount = 0;
        for(const auto& attachment : getRenderPass()->getAttachmentList())
        {
            colorCount += attachment.isDepthStencilAttachment ? 0 : 1;
        }
        m_singlePipeline->init(getFrameBuffer()->getSize(), material, getRenderPass(), vertexInput, false, instanceInput, colorCount);
        m_soloMaterial = VKRenderBackEnd::shared()->createDeviceMaterial_imp();
        m_soloMaterial->init(material);
    }

    void DeviceRenderStageVK::bindVBO(DeviceBuffer* buf)
    {
        m_list->append(DeviceCommandList::BindVertex{buf, 0});
    }

    void DeviceRenderStageVK::bindIBO(DeviceBuffer* buf, bool use32BitIndices)
    {
        m_list->append(DeviceCommandList::BindIndex{buf, use32BitIndices});
    }

    void DeviceRenderStageVK::setScissor(vec4 scissorRect)
    {
        m_list->append(DeviceCommandList::Scissor{scissorRect});
    }

    void DeviceRenderStageVK::drawElement(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance)
    {
        m_list->append(DeviceCommandList::DrawIndexed{indexCount, instanceCount, firstIndex, vertexOffset, firstInstance});
    }

    void DeviceRenderStageVK::fetchCommand()
	{
		//m_command = VKRenderBackEnd::shared()->getGeneralCommandBuffer();
	}
}
