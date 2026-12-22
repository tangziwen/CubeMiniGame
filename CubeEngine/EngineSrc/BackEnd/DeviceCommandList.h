#pragma once

#include "DeviceRenderCommand.h"
#include "Math/vec4.h"
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace tzw
{
class DeviceBuffer;
class DeviceDescriptor;
class DeviceFrameBuffer;
class DevicePipeline;
class DeviceRenderPass;

// Value commands, in graph execution order. Device resources are borrowed until
// the submission fence completes. No drawables, scene queues or pass callbacks.
class DeviceCommandList final : public DeviceRenderCommand
{
public:
    struct BeginPass
    {
        DeviceRenderPass* pass;
        DeviceFrameBuffer* target;
        vec4 color;
        vec2 depthStencil;
        std::string name;
    };
    struct EndPass {};
    struct BeginCompute { std::string name; };
    struct EndCompute {};
    struct BindPipeline { DevicePipeline* pipeline; bool compute = false; };
    struct BindDescriptors
    {
        DevicePipeline* pipeline;
        size_t first;
        uint32_t count;
        bool compute;
    };
    struct BindVertex { DeviceBuffer* buffer; uint32_t binding; };
    struct BindIndex { DeviceBuffer* buffer; bool use32Bit; };
    struct Scissor { vec4 rect; };
    struct DrawIndexed
    {
        uint32_t indexCount;
        uint32_t instanceCount = 1;
        uint32_t firstIndex = 0;
        int32_t vertexOffset = 0;
        uint32_t firstInstance = 0;
    };
    struct Dispatch { uint32_t x, y, z; };
    struct ReadbackTexture { DeviceTexture* source; DeviceBuffer* destination; };

    using Command = std::variant<BeginPass, EndPass, BeginCompute, EndCompute, BindPipeline,
        BindDescriptors, BindVertex, BindIndex, Scissor, DrawIndexed, Dispatch,
        DeviceTextureBarrier, DeviceTextureBlit, ReadbackTexture>;

    DeviceCommandList();
    void startRecord() override;
    void endRecord() override;
    bool textureBarrier(const DeviceTextureBarrier& barrier) override;
    bool blitTexture(const DeviceTextureBlit& blit) override;
    bool readbackTexture(DeviceTexture* source, DeviceTextureReadback& destination) override;
    void completeReadbacks() const;
    size_t drawCallCount(const char* passName = nullptr) const;
    void append(Command command);
    // Per-pipeline slots span every pass in this recording and are reused after the fence.
    size_t nextDrawIndex(DevicePipeline* pipeline);
    void bindDescriptors(DevicePipeline* pipeline, DeviceDescriptor* const* descriptors, uint32_t count, bool compute = false);
    const std::vector<Command>& commands() const { return m_commands; }
    DeviceDescriptor* descriptor(size_t index) const { return m_descriptors.at(index); }
    bool isReady() const { return m_ready; }

private:
    bool m_ready = false;
    std::unordered_map<DevicePipeline*, size_t> m_drawCounts;
    std::vector<Command> m_commands;
    std::vector<DeviceDescriptor*> m_descriptors;
    std::vector<DeviceTextureReadback*> m_readbacks;
};
}
