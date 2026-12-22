#include "DeviceRenderCommandVK.h"
#include "../DeviceCommandList.h"
#include "../VkRenderBackEnd.h"
#include "DeviceBufferVK.h"
#include "DeviceDescriptorVK.h"
#include "DeviceFrameBufferVK.h"
#include "DevicePipelineVK.h"
#include "DeviceRenderPassVK.h"

#include "BackEnd/vk/DeviceTextureVK.h"
#include "Utility/log/Log.h"

#include <cstdlib>

namespace tzw
{
namespace
{
bool toVkLayout(DeviceTextureLayout layout, VkImageLayout& outLayout)
{
	switch(layout)
	{
	case DeviceTextureLayout::ColorAttachment:
		outLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		return true;
	case DeviceTextureLayout::DepthAttachment:
		outLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		return true;
	case DeviceTextureLayout::DepthRead:
		outLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
		return true;
	case DeviceTextureLayout::ShaderRead:
		outLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		return true;
	case DeviceTextureLayout::TransferSrc:
		outLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		return true;
	case DeviceTextureLayout::TransferDst:
		outLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		return true;
	case DeviceTextureLayout::General:
		outLayout = VK_IMAGE_LAYOUT_GENERAL;
		return true;
	case DeviceTextureLayout::Present:
		outLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		return true;
	case DeviceTextureLayout::Undefined:
		outLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		return true;
	case DeviceTextureLayout::Unknown:
		break;
	}
	return false;
}

bool toVkState(const DeviceTextureState& state, VkImageLayout& layout, VkPipelineStageFlags& stage, VkAccessFlags& access)
{
	if(!toVkLayout(state.layout, layout))
	{
		return false;
	}

	switch(state.usage)
	{
	case DeviceTextureUsage::SampledShaderRead:
		// RenderGraph sampled color and depth accesses are shared by raster and compute passes.
		stage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
		access = VK_ACCESS_SHADER_READ_BIT;
		return true;
	case DeviceTextureUsage::ComputeStorageRead:
		stage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
		access = VK_ACCESS_SHADER_READ_BIT;
		return true;
	case DeviceTextureUsage::ComputeStorageWrite:
		stage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
		access = VK_ACCESS_SHADER_WRITE_BIT;
		return true;
	case DeviceTextureUsage::ComputeStorageReadWrite:
		stage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
		access = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
		return true;
	case DeviceTextureUsage::ColorAttachmentWrite:
		stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		access = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
		return true;
	case DeviceTextureUsage::DepthAttachmentWrite:
		stage = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
		access = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
		return true;
	case DeviceTextureUsage::TransferRead:
		stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		access = VK_ACCESS_TRANSFER_READ_BIT;
		return true;
	case DeviceTextureUsage::TransferWrite:
		stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		access = VK_ACCESS_TRANSFER_WRITE_BIT;
		return true;
	case DeviceTextureUsage::Present:
		stage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
		access = 0;
		return true;
	case DeviceTextureUsage::None:
		stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
		access = 0;
		return state.layout == DeviceTextureLayout::Undefined;
	case DeviceTextureUsage::Unknown:
		break;
	}
	return false;
}
}

DeviceRenderCommandVK::DeviceRenderCommandVK(VkCommandBuffer handle)
	:DeviceRenderCommand(handle)
{
}

void DeviceRenderCommandVK::startRecord()
{
	VkCommandBufferBeginInfo beginInfoDeffered = {};
    beginInfoDeffered.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfoDeffered.flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
    
    int res = vkBeginCommandBuffer(getVK(), &beginInfoDeffered);
	if(res != VK_SUCCESS)
	{
		abort();
	}
}

void DeviceRenderCommandVK::endRecord()
{
    VK_CHECK_RESULT(vkEndCommandBuffer(getVK()));
}

bool DeviceRenderCommandVK::executeCommandList(const DeviceCommandList& list)
{
    if (!list.isReady()) return false;
    using Cmd = DeviceCommandList;
    VkCommandBuffer cmd = getVK();
    std::vector<VkClearValue> clears;
    std::vector<VkDescriptorSet> sets;
    for (const Cmd::Command& entry : list.commands())
    {
        if (const auto* pass = std::get_if<Cmd::BeginPass>(&entry))
        {
            const auto& attachments = pass->pass->getAttachmentList();
            clears.assign(attachments.size(), VkClearValue{});
            for (size_t i = 0; i < attachments.size(); ++i)
            {
                if (attachments[i].isDepthStencilAttachment)
                    clears[i].depthStencil = {pass->depthStencil.x, static_cast<uint32_t>(pass->depthStencil.y)};
                else
                    clears[i].color = {{pass->color.x, pass->color.y, pass->color.z, pass->color.w}};
            }
            VkRenderPassBeginInfo info{};
            info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            info.renderPass = static_cast<DeviceRenderPassVK*>(pass->pass)->getRenderPass();
            info.framebuffer = static_cast<DeviceFrameBufferVK*>(pass->target)->getFrameBuffer();
            const vec2 size = pass->target->getSize();
            info.renderArea.extent = {static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y)};
            info.clearValueCount = static_cast<uint32_t>(clears.size());
            info.pClearValues = clears.data();
            VKRenderBackEnd::shared()->beginDebugRegion(cmd, pass->name.c_str());
            vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
        }
        else if (std::holds_alternative<Cmd::EndPass>(entry))
        {
            vkCmdEndRenderPass(cmd);
            VKRenderBackEnd::shared()->endDebugRegion(cmd);
        }
        else if (const auto* compute = std::get_if<Cmd::BeginCompute>(&entry))
        {
            VKRenderBackEnd::shared()->beginDebugRegion(cmd, compute->name.c_str());
        }
        else if (std::holds_alternative<Cmd::EndCompute>(entry))
        {
            VKRenderBackEnd::shared()->endDebugRegion(cmd);
        }
        else if (const auto* bind = std::get_if<Cmd::BindPipeline>(&entry))
        {
            vkCmdBindPipeline(cmd, bind->compute ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS,
                static_cast<DevicePipelineVK*>(bind->pipeline)->getPipeline());
        }
        else if (const auto* descriptors = std::get_if<Cmd::BindDescriptors>(&entry))
        {
            sets.resize(descriptors->count);
            for (uint32_t i = 0; i < descriptors->count; ++i)
                sets[i] = static_cast<DeviceDescriptorVK*>(list.descriptor(descriptors->first + i))->getDescSet();
            vkCmdBindDescriptorSets(cmd, descriptors->compute ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS,
                static_cast<DevicePipelineVK*>(descriptors->pipeline)->getPipelineLayOut(),
                0, descriptors->count, sets.data(), 0, nullptr);
        }
        else if (const auto* vertex = std::get_if<Cmd::BindVertex>(&entry))
        {
            VkBuffer buffer = static_cast<DeviceBufferVK*>(vertex->buffer)->getBuffer();
            VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmd, vertex->binding, 1, &buffer, &offset);
        }
        else if (const auto* index = std::get_if<Cmd::BindIndex>(&entry))
        {
            vkCmdBindIndexBuffer(cmd, static_cast<DeviceBufferVK*>(index->buffer)->getBuffer(), 0,
                index->use32Bit ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
        }
        else if (const auto* scissor = std::get_if<Cmd::Scissor>(&entry))
        {
            const vec4& rect = scissor->rect;
            VkRect2D area{{static_cast<int32_t>(rect.x), static_cast<int32_t>(rect.y)},
                {static_cast<uint32_t>(rect.z), static_cast<uint32_t>(rect.w)}};
            vkCmdSetScissor(cmd, 0, 1, &area);
        }
        else if (const auto* draw = std::get_if<Cmd::DrawIndexed>(&entry))
        {
            vkCmdDrawIndexed(cmd, draw->indexCount, draw->instanceCount, draw->firstIndex, draw->vertexOffset, draw->firstInstance);
        }
        else if (const auto* dispatch = std::get_if<Cmd::Dispatch>(&entry))
        {
            vkCmdDispatch(cmd, dispatch->x, dispatch->y, dispatch->z);
        }
        else if (const auto* barrier = std::get_if<DeviceTextureBarrier>(&entry))
        {
            if (!textureBarrier(*barrier)) return false;
        }
        else if (const auto* blit = std::get_if<DeviceTextureBlit>(&entry))
        {
            if (!blitTexture(*blit)) return false;
        }
        else if (const auto* copy = std::get_if<Cmd::ReadbackTexture>(&entry))
        {
            auto* texture = static_cast<DeviceTextureVK*>(copy->source);
            auto* buffer = static_cast<DeviceBufferVK*>(copy->destination);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {uint32_t(texture->m_metaInfo.width), uint32_t(texture->m_metaInfo.height), 1};
            vkCmdCopyImageToBuffer(cmd, texture->getImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   buffer->getBuffer(), 1, &region);
            VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
            host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            host.srcQueueFamilyIndex = host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            host.buffer = buffer->getBuffer();
            host.size = VK_WHOLE_SIZE;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                                 0, 0, nullptr, 1, &host, 0, nullptr);
        }
        else return false;
    }
    return true;
}

bool DeviceRenderCommandVK::textureBarrier(const DeviceTextureBarrier& barrier)
{
	auto texture = dynamic_cast<DeviceTextureVK*>(barrier.texture);
	if(!texture || barrier.levelCount == 0 || barrier.after.layout == DeviceTextureLayout::Undefined)
	{
		tlogError("DeviceRenderCommandVK textureBarrier received an invalid texture or mip range.");
		return false;
	}

	VkImageLayout oldLayout;
	VkImageLayout newLayout;
	VkPipelineStageFlags srcStage = {};
	VkPipelineStageFlags dstStage = {};
	VkAccessFlags srcAccess = {};
	VkAccessFlags dstAccess = {};
	if(!toVkState(barrier.before, oldLayout, srcStage, srcAccess)
		|| !toVkState(barrier.after, newLayout, dstStage, dstAccess))
	{
		tlogError("DeviceRenderCommandVK textureBarrier received an unsupported state.");
		return false;
	}

	VkImageMemoryBarrier imageBarrier{};
	imageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	imageBarrier.oldLayout = oldLayout;
	imageBarrier.newLayout = newLayout;
	imageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	imageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	imageBarrier.image = texture->getImage();
	imageBarrier.subresourceRange.aspectMask = texture->getImageAspectFlag();
	imageBarrier.subresourceRange.baseMipLevel = barrier.baseMipLevel;
	imageBarrier.subresourceRange.levelCount = barrier.levelCount;
	imageBarrier.subresourceRange.baseArrayLayer = 0;
	imageBarrier.subresourceRange.layerCount = 1;
	imageBarrier.srcAccessMask = srcAccess;
	imageBarrier.dstAccessMask = dstAccess;

	vkCmdPipelineBarrier(getVK(), srcStage, dstStage, 0,
		0, nullptr, 0, nullptr, 1, &imageBarrier);
	return true;
}

bool DeviceRenderCommandVK::blitTexture(const DeviceTextureBlit& blit)
{
	auto source = dynamic_cast<DeviceTextureVK*>(blit.source);
	auto destination = dynamic_cast<DeviceTextureVK*>(blit.destination);
	if(!source || !destination || blit.size.x <= 0 || blit.size.y <= 0
		|| source->getTextureRole() != destination->getTextureRole())
	{
		tlogError("DeviceRenderCommandVK blitTexture received incompatible resources.");
		return false;
	}

	VkImageBlit region{};
	region.srcOffsets[0] = {0, 0, 0};
	region.srcOffsets[1] = {static_cast<int32_t>(blit.size.x), static_cast<int32_t>(blit.size.y), 1};
	region.srcSubresource.aspectMask = source->getImageAspectFlag();
	region.srcSubresource.mipLevel = blit.sourceMipLevel;
	region.srcSubresource.baseArrayLayer = 0;
	region.srcSubresource.layerCount = 1;
	region.dstOffsets[0] = {0, 0, 0};
	region.dstOffsets[1] = {static_cast<int32_t>(blit.size.x), static_cast<int32_t>(blit.size.y), 1};
	region.dstSubresource.aspectMask = destination->getImageAspectFlag();
	region.dstSubresource.mipLevel = blit.destinationMipLevel;
	region.dstSubresource.baseArrayLayer = 0;
	region.dstSubresource.layerCount = 1;

	vkCmdBlitImage(getVK(), source->getImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		destination->getImage(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		1, &region, VK_FILTER_NEAREST);
	return true;
}

}
