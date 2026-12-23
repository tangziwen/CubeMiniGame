#include "BackEnd/DeviceFrameBuffer.h"
#include "BackEnd/DeviceShaderCollection.h"
#include "3D/Model/Model.h"
#include "3D/ShadowMap/ShadowMap.h"
#include "3D/Vegetation/FoliageSystem.h"
#include "Scene/SceneMgr.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include "Utility/file/Tfile.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include "BackEnd/DeviceRenderCommand.h"
#include "BackEnd/DeviceCommandList.h"
#include "BackEnd/vk/DeviceRenderStageVK.h"
#include "Rendering/RenderThread.h"
#include "Rendering/RenderScene.h"
#include "Rendering/ShadowView.h"
#include "Rendering/HiZ.h"
#include "Rendering/RenderSettings.h"
#include "Mesh/InstancedMesh.h"
#include "Scene/OctreeScene.h"
#include "3D/Terrain/TerrainDrawableNode.h"
#include "Rendering/RenderViewData.h"
#include <future>
#include <stdexcept>
#include "BackEnd/DeviceTexture.h"
#include "BackEnd/DeviceRenderStage.h"
#include "BackEnd/RenderBackEndBase.h"
#include "Base/Camera.h"
#include "Engine/Engine.h"
#include "Technique/MaterialInstance.h"
#include <cstring>
#include <limits>
#include "Rendering/RenderGraph.h"

#include <iostream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace tzw
{
class RenderGraphTestAccess
{
public:
	static void markGraphOwnedAndUninitialized(RenderGraph& graph, RenderGraphResourceHandle handle)
	{
		auto& resource = graph.m_resources[handle.index()];
		resource.desc.imported = false;
		resource.contentsInitialized = false;
	}

	static RenderGraphPassDesc& pass(RenderGraph& graph, RenderGraphNode node)
	{
		return graph.m_passes[node.passHandle().index()];
	}

	static bool finishRasterPass(RenderGraph& graph, RenderGraphContext& context, RenderGraphResourceHandle target,
		DeviceRenderPass* renderPass, const std::vector<RenderGraphResourceAccess>& accesses, std::string& message)
	{
		RenderGraphPassDesc pass;
		pass.name = "RasterFinalState";
		pass.kind = RenderGraphPassKind::Raster;
		pass.renderPass = renderPass;
		pass.frameBufferResource = target;
		pass.resourceAccesses = accesses;
		return graph.updateResourceStatesAfterPass(context, pass, message);
	}

	static DeviceTextureState colorState(const RenderGraph& graph, RenderGraphResourceHandle handle)
	{
		return graph.m_resources[handle.index()].currentColorState;
	}
};

namespace
{
class FakeTexture final : public DeviceTexture
{
public:
    explicit FakeTexture(int* destroyed = nullptr) : destroyed(destroyed) {}
    ~FakeTexture() override { if(destroyed) ++*destroyed; }
    int* destroyed;
};

class FakeFrameBuffer final : public DeviceFrameBuffer
{
public:
	FakeFrameBuffer(std::vector<DeviceTexture*> colors, DeviceTexture* depth = nullptr, vec2 size = vec2(64.0f, 64.0f))
	{
		m_textureList = std::move(colors);
		if(depth)
		{
			m_textureList.emplace_back(depth);
		}
		m_depthTexture = depth;
		m_size = size;
	}

	void init(int width, int height, DeviceRenderPass*) override
	{
		m_size = vec2(static_cast<float>(width), static_cast<float>(height));
	}

	void initWithTextures(DeviceRenderPass*, const std::vector<DeviceTexture*>& textureList, int width, int height) override
	{
		m_textureList = textureList;
		m_size = vec2(static_cast<float>(width), static_cast<float>(height));
	}

	void init(DeviceTexture* texture, DeviceTexture* depth, DeviceRenderPass*) override
	{
		m_textureList.clear();
		if(texture)
		{
			m_textureList.emplace_back(texture);
		}
		if(depth)
		{
			m_textureList.emplace_back(depth);
		}
		m_depthTexture = depth;
	}

	DeviceTexture* getDepthMap() override
	{
		return m_depthTexture;
	}

	std::vector<DeviceTexture*>& getTextureList() override
	{
		return m_textureList;
	}

	vec2 getSize() override
	{
		return m_size;
	}
};

class FakeRenderPass final : public DeviceRenderPass
{
public:
	void init(const DeviceAttachmentInfoList& attachments, OpType opType, bool transitionToRead, bool outputToScreen = false) override
	{
		m_attachmentList = attachments;
		m_opType = opType;
		m_isNeedTransitionToRead = transitionToRead;
		m_isOutPutToScreen = outputToScreen;
	}
};

class FakeRenderCommand final : public DeviceRenderCommand
{
public:
	FakeRenderCommand()
		: DeviceRenderCommand(nullptr)
	{
	}

	void startRecord() override
	{
	}

	void endRecord() override
	{
	}

	bool textureBarrier(const DeviceTextureBarrier& barrier) override
	{
		barriers.emplace_back(barrier);
		return acceptBarriers;
	}

	bool blitTexture(const DeviceTextureBlit& blit) override
	{
		blits.emplace_back(blit);
		return acceptBlits;
	}

	bool acceptBarriers = true;
	bool acceptBlits = true;
	std::vector<DeviceTextureBarrier> barriers;
	std::vector<DeviceTextureBlit> blits;
};

class FakeBuffer final : public DeviceBuffer
{
public:
    explicit FakeBuffer(int* destroyed = nullptr) : destroyed(destroyed) {}
    ~FakeBuffer() override { if (destroyed) ++*destroyed; }
    int* destroyed;
	void allocate(void* data, size_t size) override
	{
		const auto bytes = static_cast<const uint8_t*>(data);
		upload.assign(bytes, bytes + size);
	}
    void allocateAndSet(size_t capacity, void* data, size_t size) override
    {
        upload.resize(capacity);
        std::memcpy(upload.data(), data, size);
    }
	bool init(DeviceBufferType type) override { m_type = type; return true; }
    size_t getSize() override { return upload.size(); }
    void allocateEmpty(size_t size) override { upload.resize(size); }
    bool copyTo(void* data, size_t size) override
    {
        if (size > upload.size()) return false;
        std::memcpy(data, upload.data(), size);
        return true;
    }
	void bind() override {}
	void setUsePool(bool) override {}
    void map(size_t offset, size_t size) override
    {
        mappedOffset = offset;
        mappedSize = size;
    }
    void copyFrom(void* data, size_t size, size_t offset) override
    {
        std::memcpy(upload.data() + mappedOffset + offset, data, size);
    }
    size_t mappedOffset = 0, mappedSize = 0;
	std::vector<uint8_t> upload;
};

class FakeDescriptor final : public DeviceDescriptor
{
public:
	bool hasBinding(unsigned) const override { return true; }
	void updateDescriptorByBinding(int, DeviceTexture*) override {}
	void updateDescriptorByBinding(int, std::vector<DeviceTexture*>&) override {}
	void updateDescriptorByBinding(int, DeviceBuffer*, size_t, size_t) override {}
	void updateDescriptorByBinding(int, DeviceItemBuffer*) override {}
	void updateDescriptorByBindingAsStorageImage(int, DeviceTexture*) override {}
    bool updateUniformByBinding(int binding, const void* data, size_t size) override
    {
        if(!data || !size) return false;
        uniformBinding = binding;
        auto bytes = static_cast<const uint8_t*>(data);
        uniform.assign(bytes, bytes + size);
        return true;
    }
    int uniformBinding = -1;
    std::vector<uint8_t> uniform;
};

class FakeMaterial final : public DeviceMaterial
{
public:
    DeviceDescriptor* getMaterialDescriptorSet() override { return &descriptor; }
    void updateUniform() override {}
    void initCompute(DeviceShaderCollection*) override {}
    void init(MaterialBinding*, MaterialTechniqueType) override {}
    void updateUniformSingle(std::string, void*, size_t) override {}
    void updateMaterialDescriptorSet() override {}
    FakeDescriptor descriptor;
};

class FakePipeline final : public DevicePipeline
{
public:
	void initCompute(DeviceShaderCollection*) override {}
	void init(vec2, MaterialBinding*, DeviceRenderPass*, VertexLayout, bool, VertexLayout, int,
		MaterialTechniqueType) override {}
	void resetItemWiseDescritporSet() override {}
	DeviceDescriptor* giveItemWiseDescriptorSet() override { return &descriptor; }
	FakeDescriptor descriptor;
};

class FakeStage final : public DeviceRenderStage
{
public:
	void finish() override {}
	void draw(RenderQueue* queue, MaterialTechniqueType) override { lastQueue = queue; }
	void drawScreenQuad() override {}
	void drawSphere() override {}
	void dispatch(unsigned int, unsigned int, unsigned int) override {}
	void beginCompute() override {}
	void endCompute() override {}
	void createSinglePipeline(MaterialInstance*, const VertexLayout&, bool) override { m_singlePipeline = new FakePipeline(); }
	void bindSinglePipelineDescriptor() override {}
	void bindSinglePipelineDescriptor(DeviceDescriptor* descriptor) override
    {
        auto fake = static_cast<FakeDescriptor*>(descriptor);
        uniformBindings.push_back(fake->uniformBinding);
        uniformUploads.push_back(fake->uniform);
    }
	void bindSinglePipelineDescriptorCompute() override {}
	void bindPipeline(DevicePipeline*) override {}
	void bindDescriptor(DevicePipeline*, std::vector<DeviceDescriptor*>) override {}
	void beginRenderPass(DeviceFrameBuffer*, vec4, vec2) override { observedCamera = m_viewCamera; }
	void endRenderPass() override {}
	void bindVBO(DeviceBuffer*) override {}
	void bindIBO(DeviceBuffer*, bool use32BitIndices) override { index32 = use32BitIndices; }
	void setScissor(vec4 rect) override { scissor = rect; }
	void drawElement(uint32_t count, uint32_t, uint32_t first, int32_t offset, uint32_t) override
	{
		drawCount++;
		lastIndexCount = count;
		lastFirstIndex = first;
		lastVertexOffset = offset;
	}
	std::vector<int> uniformBindings;
    std::vector<std::vector<uint8_t>> uniformUploads;
	RenderQueue* lastQueue = nullptr;
	Camera* observedCamera = nullptr;
	bool index32 = false;
	int drawCount = 0;
	uint32_t lastIndexCount = 0, lastFirstIndex = 0;
	int32_t lastVertexOffset = 0;
	vec4 scissor;
protected:
	void fetchCommand() override {}
};

class FakeShaderCollection final : public DeviceShaderCollection
{
public:
    bool create() override { return true; }
    bool finish() override { return true; }
    void addShader(const unsigned char*, size_t, DeviceShaderType type, const ShaderSource& source, const ShaderDefines&) override
    {
        if(type == DeviceShaderType::VertexShader) vs = source;
        if(type == DeviceShaderType::FragmentShader) fs = source;
    }
    ShaderSource vs, fs;
};

class FakeBackend final : public RenderBackEndBase
{
public:
	FakeBackend() : previous(Engine::shared()->getRenderBackEnd()) { Engine::shared()->setRenderBackEnd(this); }
	~FakeBackend() { Engine::shared()->setRenderBackEnd(previous); }
	DeviceTexture* loadTextureRaw_imp(const unsigned char*, int, int, ImageFormat, unsigned int) override { return new FakeTexture(); }
	DeviceTexture* createTexture_imp(const DeviceTextureDesc& desc) override
    {
        lastTextureDesc = desc;
        auto texture = new FakeTexture(&destroyedTextures);
        texture->m_metaInfo.width = desc.width;
        texture->m_metaInfo.height = desc.height;
        texture->m_metaInfo.m_imageFormat = desc.format;
        texture->setTextureRole(desc.role);
        texture->setTextureUsage(desc.usage);
        return texture;
    }
    DeviceShaderCollection* createShader_imp() override { return new FakeShaderCollection(); }
    DeviceTexture* loadTexture_imp(const unsigned char*, size_t, unsigned int) override { return new FakeTexture(); }
	DeviceBuffer* createBuffer_imp() override { return new FakeBuffer(bufferCounter); }
	DeviceRenderPass* createDeviceRenderpass_imp() override { return new FakeRenderPass(); }
	DevicePipeline* createPipeline_imp() override { return new FakePipeline(); }
    DeviceMaterial* createDeviceMaterial_imp() override { return new FakeMaterial(); }
	DeviceRenderStage* createRenderStage_imp() override
	{
		auto stage = new FakeStage();
		stages.emplace_back(stage);
		return stage;
	}
	DeviceFrameBuffer* createFrameBuffer_imp() override { return nullptr; }
	DeviceFrameBuffer* getSwapChainFrameBuffer(unsigned int index) override { return swapchain.at(index); }
    unsigned int getSwapChainImageCount() const override { return static_cast<unsigned int>(swapchain.size()); }
	FrameStatus prepareFrame() override { return FrameStatus::Ready; }
	void endFrame(RenderPath*) override {}
	DeviceTextureDesc lastTextureDesc;
    int destroyedTextures = 0;
    int* bufferCounter = nullptr;
	RenderBackEndBase* previous;
	std::vector<DeviceFrameBuffer*> swapchain;
	std::vector<FakeStage*> stages;
};

int failureCount = 0;

void expect(bool condition, const std::string& message)
{
	if(condition)
	{
		return;
	}
	failureCount++;
	std::cerr << "FAILED: " << message << '\n';
}

void testDeviceCommandList()
{
    DeviceCommandList list;
    FakeTexture texture;
    FakeDescriptor first, second;
    FakePipeline pipeline, other;
    list.startRecord();
    expect(list.nextDrawIndex(&pipeline) == 0 && list.nextDrawIndex(&other) == 0 &&
        list.nextDrawIndex(&pipeline) == 1, "draw slots must be unique within each pipeline recording");
    DeviceTextureBarrier barrier;
    barrier.texture = &texture;
    barrier.after.layout = DeviceTextureLayout::ShaderRead;
    expect(list.textureBarrier(barrier), "valid barrier must be recorded");
    barrier.texture = nullptr;
    expect(!list.textureBarrier(barrier), "null texture must not record a barrier");
    {
        DeviceDescriptor* descriptors[] = {&first, &second};
        list.bindDescriptors(&pipeline, descriptors, 2);
        descriptors[0] = nullptr;
    }
    list.append(DeviceCommandList::DrawIndexed{42, 3, 5, -7, 2});
    list.endRecord();
    expect(list.isReady() && list.commands().size() == 3, "sealed list must preserve command count");
    expect(std::get<DeviceTextureBarrier>(list.commands()[0]).texture == &texture, "barrier must be a value copy");
    const auto& binding = std::get<DeviceCommandList::BindDescriptors>(list.commands()[1]);
    expect(binding.count == 2 && list.descriptor(binding.first) == &first && list.descriptor(binding.first + 1) == &second,
        "descriptor binding must outlive the caller's array");
    const auto& draw = std::get<DeviceCommandList::DrawIndexed>(list.commands()[2]);
    expect(draw.indexCount == 42 && draw.instanceCount == 3 && draw.firstIndex == 5
        && draw.vertexOffset == -7 && draw.firstInstance == 2, "indexed draw arguments must survive handoff");
    bool rejected = false;
    try { list.append(DeviceCommandList::EndPass{}); }
    catch (const std::logic_error&) { rejected = true; }
    expect(rejected, "a finished list must reject new commands");
    list.startRecord();
    expect(!list.isReady() && list.commands().empty() && list.nextDrawIndex(&pipeline) == 0,
        "the next frame must start empty and reuse draw slots");
}

void testVulkanStageRecording()
{
    // Building the list must not touch Vulkan, even with CPU-only resources.
    FakeTexture color;
    FakeFrameBuffer target({&color});
    FakeRenderPass pass;
    FakeBuffer vertices, indices;
    FakePipeline pipeline;
    FakeDescriptor descriptor;
    DeviceCommandList list;
    list.startRecord();
    {
        DeviceRenderStageVK stage;
        stage.init(&pass, &target);
        stage.setName("Overlay");
        stage.prepare(&list);
        stage.beginRenderPass();
        stage.bindPipeline(&pipeline);
        stage.bindDescriptor(&pipeline, {&descriptor});
        stage.bindVBO(&vertices);
        stage.bindIBO(&indices, true);
        stage.setScissor(vec4(1, 2, 3, 4));
        stage.drawElement(9, 2, 5, -1, 0);
        stage.endRenderPass();
        stage.finish();
    }
    list.endRecord();
    using Cmd = DeviceCommandList;
    const auto& commands = list.commands();
    expect(commands.size() == 8, "Vulkan stage must record the whole pass");
    expect(list.drawCallCount() == 1 && list.drawCallCount("Overlay") == 1 && list.drawCallCount("GBufferPass") == 0,
        "the draw counter filters by submitted pass and counts an instanced draw once");
    const auto& begin = std::get<Cmd::BeginPass>(commands.at(0));
    expect(begin.name == "Overlay" && begin.target == &target && begin.pass == &pass,
        "pass parameters must be independent of the stage lifetime");
    expect(std::get<Cmd::BindPipeline>(commands.at(1)).pipeline == &pipeline &&
        list.descriptor(std::get<Cmd::BindDescriptors>(commands.at(2)).first) == &descriptor,
        "pipeline and descriptors must precede drawing");
    expect(std::get<Cmd::BindVertex>(commands.at(3)).buffer == &vertices &&
        std::get<Cmd::BindIndex>(commands.at(4)).use32Bit && std::get<Cmd::Scissor>(commands.at(5)).rect.z == 3 &&
        std::get<Cmd::DrawIndexed>(commands.at(6)).vertexOffset == -1 && std::holds_alternative<Cmd::EndPass>(commands.at(7)),
        "buffer, scissor, draw and end-pass commands must retain order and arguments");
}

void testRenderThread()
{
    RenderThread thread;
    expect(!IS_IN_RENDER_THREAD(), "the frame producer is outside the render thread");
    bool inlineBuild = false, inlinePlayback = false;
    const auto producer = std::this_thread::get_id();
    thread.submit([&] { inlineBuild = IS_IN_RENDER_THREAD() && std::this_thread::get_id() == producer; },
        [&] { inlinePlayback = IS_IN_RENDER_THREAD() && std::this_thread::get_id() == producer; }, false);
    expect(inlineBuild && inlinePlayback && !IS_IN_RENDER_THREAD(), "inline submission scopes the render role to both callbacks");
    try { thread.submit([] { throw std::runtime_error("inline"); }, [] {}, false); }
    catch (const std::runtime_error&) {}
    expect(!IS_IN_RENDER_THREAD(), "an inline error restores the producer role");
    bool inBuild = false, inPlayback = false, overlapped = false;
    std::thread::id builder, executor;
    std::promise<void> release;
    auto ready = release.get_future();
    int draws = 0;
    DeviceCommandList list;
    thread.submit([&]
    {
        overlapped = ready.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
        inBuild = IS_IN_RENDER_THREAD();
        builder = std::this_thread::get_id();
        thread.flush();
        list.startRecord();
        list.append(DeviceCommandList::DrawIndexed{6});
        list.endRecord();
    }, [&]
    {
        inPlayback = IS_IN_RENDER_THREAD();
        executor = std::this_thread::get_id();
        if (list.isReady()) draws = static_cast<int>(list.commands().size());
    });
    release.set_value();
    thread.flush();
    expect(overlapped && builder != producer && list.isReady(), "the producer resumes before the render thread finishes building");
    expect(inBuild && inPlayback && builder == executor && draws == 1, "the same render thread must play the list before flush returns");
    std::atomic<int> completed{0};
    for (int i = 1; i <= 32; ++i)
    {
        thread.submit([&] { list.startRecord(); list.endRecord(); }, [&] { ++draws; ++completed; });
        expect(i - completed.load() <= 1, "logic can be at most one frame ahead of completed playback");
    }
    thread.shutdown();
    expect(draws == 33, "shutdown must drain the last frame");
    thread.shutdown();

    RenderThread failing;
    bool propagated = false;
    try { failing.submit([] { throw std::runtime_error("build"); }, [] {}); failing.flush(); }
    catch (const std::runtime_error&) { propagated = true; }
    expect(propagated, "build failure must reach the next synchronization point");

    RenderThread failedPlayback;
    propagated = false;
    try
    {
        failedPlayback.submit([] {}, [] { throw std::runtime_error("playback"); });
        failedPlayback.flush();
    }
    catch (const std::runtime_error&) { propagated = true; }
    expect(propagated, "playback failure must be observed by the next synchronization point");
}

void testItemBufferRange()
{
    FakeBuffer buffer;
    buffer.upload.resize(256, 0);
    DeviceItemBuffer item{&buffer, 96, 16};
    const uint8_t bytes[] = {5, 6};
    item.map();
    item.copyFrom(bytes, sizeof(bytes), 4);
    item.unMap();
    expect(buffer.mappedOffset == 96 && buffer.mappedSize == 16, "map only the borrowed uniform range");
    expect(buffer.upload[100] == 5 && buffer.upload[101] == 6 && buffer.upload[196] == 0,
        "apply item offset exactly once");
}

void testModelProxyFrames(Model& model, MaterialBinding* shadowMaterial)
{
    DrawableFrame frame;
    RenderQueue scene, shadow;
    RenderScene renderScene;
    const DrawPassTypeMask passes = DrawPassType::GBuffer | DrawPassType::Transparent;
    DrawableView view, cascade;
    view.passes = passes;
    cascade.passes = DrawPassType::Shadow;
    cascade.type = RenderViewType::Shadow;
    cascade.view.setTranslate(vec3(17, 0, 0));
    cascade.shadowRange.update(vec3(-5, -5, -5));
    cascade.shadowRange.update(vec3(5, 5, 5));
    cascade.shadowMaterial = shadowMaterial;
    model.setIsAccpectOcTtree(true);
    model.setLocalAABB(cascade.shadowRange);
    model.setNeedToUpdate(true);
    model.reCache();
    RenderThread worker;
    const auto resolve = [&]
    {
        frame.syncResources();
        worker.submit([&]
        {
            renderScene.applyUpdates(frame);
            renderScene.collect(view, scene);
            renderScene.collect(cascade, shadow);
        }, [] {});
        worker.flush();
    };
    const auto next = [&]
    {
        frame.clear();
    };
    model.setCastShadow(true);
    model.setOutlineEnabled(true);
    model.setOutlineColor(vec4(1, 0, 0, 1));
    model.syncRenderProxy(frame);
    expect(frame.updates.size() == 1 && frame.entries.size() == 1 && scene.getList().empty(),
        "all views share one proxy update and one instance snapshot without immediate model draws");
    resolve();
    const auto& commands = scene.getList();
    expect(commands.size() == 2 && commands[0].getMesh() == model.getMesh(0) &&
        commands[1].getMesh() == model.getMesh(1), "submesh order must survive proxy expansion");
    const auto& first = commands.at(0);
    auto handle = frame.entries.at(0).proxy;
    auto previous = first;
    expect(first.isOutlineEnabled() && first.outlineColor().y == 0,
        "proxy draws carry outline data without a source object");
    expect(shadow.getList().size() == 2 && shadow.getList()[0].getMat() == shadowMaterial &&
        shadow.getList()[0].m_transInfo.m_viewMatrix.getTranslation().x == 17 &&
        first.getMat() == model.getMat(0)->syncRenderProxy().get(),
        "a shadow-only queue must resolve its own camera and override material");
    next();
    model.setPos(42, 0, 0);
    model.reCache();
    model.setColor(vec4(0.25f, 1, 1, 1));
    model.setOutlineEnabled(false);
    model.setCastShadow(false);
    model.setDrawPassMask(DrawPassType::Transparent);
    model.syncRenderProxy(frame);
    model.setColor(vec4(1, 0, 0, 1));
    expect(frame.updates.empty(), "transforms, tint, outline and pass flags must not rebuild stable sections");
    resolve();
    expect(commands.size() == 2 && frame.entries.at(0).proxy == handle &&
        commands[0].m_transInfo.m_worldMatrix.getTranslation().x == 42 && commands[0].m_transInfo.tint.x == 0.25f &&
        !commands[0].isOutlineEnabled() && commands[0].getDrawPassMask() == DrawPassType::Transparent &&
        shadow.getList().empty(), "frame data must change independently of persistent bindings");
    expect(previous.isOutlineEnabled() && previous.m_transInfo.m_worldMatrix.getTranslation().x != 42 &&
        previous.m_transInfo.tint.x != 0.25f && !previous.hasDrawPass(DrawPassType::Transparent),
        "applying a new proxy state must not change the previous command");
    next();
    model.setIsVisible(false);
    MaterialInstance* local = model.getOrCreateMaterialInstance(1);
    model.syncRenderProxy(frame);
    expect(frame.updates.empty() && frame.entries.empty(), "hidden models must defer dirty bindings");
    model.setIsVisible(true);
    model.setCurrPose(model.addExtraMeshList({model.getMesh(1)}));
    model.syncRenderProxy(frame);
    expect(frame.updates.size() == 1, "multiple edits coalesce on the first visible submission");
    resolve();
    expect(commands.size() == 1 && commands[0].getMat() == local->syncRenderProxy().get() && frame.entries.at(0).proxy == handle,
        "alternate poses must use their own mesh material slots without replacing the proxy");
    next();
    model.setCurrPose(-1);
    model.setSlotMaterial(1, shadowMaterial);
    model.setMeshList({model.getMesh(1)});
    model.syncRenderProxy(frame);
    resolve();
    expect(commands.size() == 1 && commands[0].getMat() == shadowMaterial->syncRenderProxy().get(),
        "changes to the base mesh list and slot bindings reach the same proxy");
    model.setIsAccpectOcTtree(false);
}

std::shared_ptr<Mesh> makeTerrainTriangle(bool upload = true)
{
    auto mesh = std::make_shared<Mesh>();
    mesh->addVertex(VertexData(vec3(0, 0, 0)));
    mesh->addVertex(VertexData(vec3(0.5f, 0, 0)));
    mesh->addVertex(VertexData(vec3(0, 0.5f, 0)));
    mesh->addIndex(0);
    mesh->addIndex(1);
    mesh->addIndex(2);
    mesh->calculateAABB();
    if (upload) mesh->submit();
    return mesh;
}

void testFrameResourceRetirement()
{
    FakeBackend backend;
    int buffers = 0, textures = 0, waits = 0;
    backend.bufferCounter = &buffers;
    backend.setFrameWait([&] { ++waits; });
    auto mesh = makeTerrainTriangle();
    auto* indexBuffer = static_cast<FakeBuffer*>(mesh->getIndexBuf()->bufferId());
    auto* texture = new FakeTexture(&textures);
    texture->m_uid = 42;
    RenderThread worker;
    std::promise<void> retired;
    auto ready = retired.get_future();
    bool readable = false;
    worker.submit([] {}, [&]
    {
        ready.wait();
        readable = !indexBuffer->upload.empty() && texture->m_uid == 42;
        g_RetireDeviceResource(new FakeBuffer(&buffers));
    });
    mesh.reset();
    g_RetireDeviceResource(texture);
    expect(waits == 0 && buffers == 0 && textures == 0, "resource retirement does not block or delete in-flight assets");
    retired.set_value();
    worker.flush();
    expect(readable && buffers == 0 && textures == 0, "playback retains the previous frame's device resources");
    backend.releaseRetiredResources();
    backend.releaseRetiredResources();
    expect(buffers == 3 && textures == 1, "the frame boundary frees producer and worker resources exactly once");
    {
        RenderBuffer buffer(RenderBuffer::Type::VERTEX);
        buffer.create();
        DeviceBuffer* first = buffer.bufferId();
        buffer.create();
        expect(buffer.bufferId() != first && buffers == 3, "recreation retires the old binding until handoff");
    }
    backend.releaseRetiredResources();
    expect(buffers == 5, "both superseded and current buffers are released");
    backend.setFrameWait({});
    g_RetireDeviceResource(new FakeBuffer(&buffers));
    expect(buffers == 6, "outside renderer lifetime device resources release immediately");
}

void testRenderSceneCollection(Scene& scene, MaterialBinding* shadowMaterial)
{
    OctreeScene octree;
    AABB world;
    world.update(vec3(-256, -256, -256));
    world.update(vec3(256, 256, 256));
    octree.init(world);
    scene.setOctreeScene(&octree);

    auto* parent = Node::create();
    scene.addNode(parent);
    auto* model = Model::create("wheel.tzw", true);
    auto* material = model->getOrCreateMaterialInstance(0);
    parent->addChild(model);
    AABB local;
    local.update(vec3(-0.25f, -0.25f, -0.25f));
    local.update(vec3(0.25f, 0.25f, 0.25f));
    model->setLocalAABB(local);
    model->setCastShadow(true);
    parent->setPos(12, 0, 0);

    auto* terrain = new TerrainDrawableNode();
    scene.addNode(terrain);
    auto dynamicMesh = makeTerrainTriangle();
    MeshRenderProxy meshProxy;
    meshProxy.sync(dynamicMesh.get());
    dynamicMesh->clearIndices();
    expect(meshProxy.indexCount == 3 && meshProxy.indexBuffer == dynamicMesh->getIndexBuf()->bufferId(),
        "rebuilding CPU geometry preserves the submitted index count and device buffer");
    DrawableFrame dynamicFrame;
    auto dynamicProxy = std::make_shared<DrawableRenderProxy>();
    dynamicFrame.entries.emplace_back().proxy = dynamicProxy;
    dynamicProxy->sections.push_back({dynamicMesh.get(), material, nullptr, dynamicMesh});
    dynamicMesh->addIndex(0);
    dynamicMesh->addIndex(1);
    dynamicMesh->addIndex(2);
    dynamicMesh->reSubmit();
    dynamicFrame.syncResources();
    expect(dynamicProxy->sections[0].meshProxy.indexCount == 3, "first handoff captures a mutable mesh");
    dynamicMesh->addIndex(0);
    dynamicMesh->addIndex(2);
    dynamicMesh->addIndex(1);
    dynamicMesh->reSubmit();
    dynamicFrame.syncResources();
    expect(dynamicProxy->sections[0].meshProxy.indexCount == 6,
        "a dynamic index upload refreshes an existing section without rebinding");
    auto mesh = makeTerrainTriangle(false);
    std::weak_ptr<Mesh> oldMesh = mesh;
    terrain->bind({}, {}, mesh, material, 1);
    terrain->setCastShadow(true);
    terrain->setDebugWireframeEnabled(true);
    DrawableFrame frame;
    RenderScene renderScene;
    RenderThread worker;
    RenderQueue main, additional, shadows[3];
    DrawableView view, other, cascades[3];
    view.passes = other.passes = DrawPassType::GBuffer;
    view.frustum.initFrustumFromProjectMatrix(Matrix44());
    other.view.setTranslate(vec3(-12, 0, 0));
    other.frustum.initFrustumFromProjectMatrix(other.view);
    for (int i = 0; i < 3; ++i)
    {
        auto& cascade = cascades[i];
        cascade.type = RenderViewType::Shadow;
        cascade.passes = DrawPassType::Shadow;
        cascade.shadowMaterial = shadowMaterial;
        cascade.view.setTranslate(vec3(10.0f + i, 0, 0));
        const float x = 12.0f * i;
        cascade.shadowRange.update(vec3(x - 2, -2, -2));
        cascade.shadowRange.update(vec3(x + 2, 2, 2));
    }
    auto capture = [&]
    {
        scene.visit();
        scene.syncProxies(frame);
    };
    auto render = [&]
    {
        frame.syncResources();
        worker.submit([&]
        {
            renderScene.applyUpdates(frame);
            renderScene.collect(view, main);
            renderScene.collect(other, additional);
            for (int i = 0; i < 3; ++i)
            {
                renderScene.collect(cascades[i], shadows[i]);
            }
        }, [] {});
        worker.flush();
    };

    capture();
    expect(frame.entries.size() == 2 && frame.updates.size() == 2,
        "one scene capture includes both on-screen and off-screen objects");
    std::vector<Drawable3D*> results;
    octree.getRange(&results, static_cast<uint32_t>(DrawableFlag::Drawable), DrawPassType::All, world);
    expect(results.size() == 2, "game queries still include model and terrain");
    frame.syncResources();
    expect(!mesh->getIndexBuf()->bufferId() && frame.meshUploads.size() == 1,
        "CPU terrain stays pending until the render thread runs");
    capture();
    render();
    expect(mesh->getIndexBuf()->bufferId() && frame.meshUploads.empty(),
        "after skipping a frame the next rendered frame uploads terrain");
    auto* originalBuffer = mesh->getIndexBuf()->bufferId();
    capture();
    render();
    expect(mesh->getIndexBuf()->bufferId() == originalBuffer, "static terrain reuses its uploaded buffers");
    expect(main.getList().size() == 1 && main.getList()[0].getMesh() == mesh.get() &&
        main.getList()[0].hasDrawPass(DrawPassType::DebugLayer) &&
        main.getList()[0].m_transInfo.m_worldMatrix.getTranslation().x == 0 &&
        additional.getList().size() == 1 && additional.getList()[0].getMesh() == model->getMesh() &&
        additional.getList()[0].m_transInfo.m_viewMatrix.getTranslation().x == -12,
        "each camera culls independently and terrain uses world-space vertices");
    expect(shadows[0].getList().size() == 1 && shadows[0].getList()[0].getMesh() == mesh.get() &&
        shadows[1].getList().size() == 1 && shadows[1].getList()[0].getMesh() == model->getMesh() &&
        shadows[1].getList()[0].getMat() == shadowMaterial &&
        shadows[1].getList()[0].m_transInfo.m_viewMatrix.getTranslation().x == 11 && shadows[2].getList().empty(),
        "a caster outside the main view is independently collected for its cascade");

    capture();
    expect(frame.updates.empty(), "stationary objects reuse both proxies across views and frames");
    mesh = makeTerrainTriangle();
    terrain->bind({}, {}, mesh, material, 2);
    terrain->setDebugWireframeEnabled(false);
    parent->setIsVisible(false);
    render();
    expect(main.getList().size() == 1 && main.getList()[0].getMesh() == oldMesh.lock().get() &&
        shadows[1].getList().size() == 1, "changes after capture leave the handed-off frame intact");
    capture();
    expect(frame.entries.size() == 1 && frame.updates.size() == 1 && !oldMesh.expired(),
        "a retired terrain mesh stays alive until the renderer consumes its replacement");
    {
        auto previous = main.getList().at(0);
        render();
        expect(!oldMesh.expired() && previous.getMesh() == oldMesh.lock().get() &&
            previous.hasDrawPass(DrawPassType::DebugLayer),
            "a recorded terrain draw keeps its own resources when its proxy is rebound");
    }
    expect(oldMesh.expired() && main.getList().size() == 1 && main.getList()[0].getMesh() == mesh.get() &&
        !main.getList()[0].hasDrawPass(DrawPassType::DebugLayer) && shadows[1].getList().empty(),
        "terrain rebind replaces the old section and hidden subtrees stop drawing");

    parent->setIsVisible(true);
    parent->setPos(24, 0, 0);
    terrain->unbind();
    capture();
    render();
    expect(main.getList().empty() && shadows[0].getList().empty() && shadows[2].getList().size() == 1 &&
        shadows[2].getList()[0].m_transInfo.m_worldMatrix.getTranslation().x == 24,
        "parent transforms and terrain unbinding propagate without any view-specific submissions");

    // The original bounds straddle the root split planes. Start inside a single child.
    octree.removeObj(model);
    parent->setPos(-90, 30, 30);
    capture();
    const int previousNode = model->getOctNodeIndex();
    parent->setPos(90, 30, 30);
    capture();
    expect(previousNode > 0 && previousNode != model->getOctNodeIndex() && octree.getNodeByIndex(previousNode)->m_drawlist.empty()
        && octree.getAmount() == 1, "crossing an octant moves the object without leaving old query entries");
    parent->setPos(300, 30, 30);
    capture();
    expect(!octree.isInOctree(model) && model->getOctNodeIndex() == -1, "moving outside the tree clears membership");
    parent->setPos(24, 0, 0);
    capture();
    expect(octree.isInOctree(model) && octree.getAmount() == 1, "returning to the tree restores exactly one entry");
    model->setIsAccpectOcTtree(false);
    capture();
    render();
    expect(frame.entries.size() == 1 && main.getList().size() == 1 && additional.getList().size() == 1 &&
        shadows[2].getList().empty(), "switching to direct drawing bypasses culling without a second submission");

    model->removeFromParent();
    delete model;
    terrain->removeFromParent();
    delete terrain;
    expect(octree.getAmount() == 0, "destroying direct or unbound objects removes old octree entries");
    capture();
    render();
    expect(frame.entries.empty() && shadows[2].getList().empty(), "scene removals clear persistent membership");
    scene.setOctreeScene(nullptr);
}

InstanceData foliageInstance(float x, float z = 0.f)
{
    InstanceData instance{};
    instance.transform.setTranslate(vec3(x, 0, z));
    return instance;
}

void testFoliageClusters()
{
    VegetationInfo info("TestTree");
    info.localBounds.update(vec3(-0.25f, 0, -0.25f));
    info.localBounds.update(vec3(0.25f, 1, 0.25f));
    info.billboardSize = vec2(4, 5);
    Foliage trees(info);
    trees.addInstance(foliageInstance(1));
    trees.addInstance(foliageInstance(-0.25f));
    trees.addInstance(foliageInstance(15));
    trees.addInstance(foliageInstance(16));
    InstanceData scaled = foliageInstance(2, -0.25f);
    scaled.transform.setScale(vec3(2, 3, 1));
    trees.addInstance(scaled);
    FoliageRenderProxy first;
    trees.syncClusters(first);
    expect(first.clusters.size() == 4 && first.clusters[2]->instances.size() == 2,
        "floor maps both negative axes and exact cell edges to separate clusters");
    expect(first.clusters[1]->bounds.isInside(vec3(2, 15, 3.75f)) &&
        first.clusters[1]->bounds.isInside(vec3(-2, 0, -0.25f)), "scaled billboards cover every camera heading");
    trees.removeInstance(0);
    FoliageRenderProxy second;
    trees.syncClusters(second);
    expect(first.clusters[0] == second.clusters[0] && first.clusters[2] != second.clusters[2] &&
        first.clusters[2]->origins.min().x == 1 && second.clusters[2]->origins.min().x == 15 &&
        second.clusters[2]->bounds.min().x == 13, "removal shrinks only the edited cluster and preserves the in-flight frame");
    expect(trees.instanceAt(1).transform.getTranslation().x == 15 && trees.instanceAt(2).transform.getTranslation().x == 16,
        "picking indices retain insertion order across cells");
    trees.addInstance(foliageInstance(3));
    trees.removeInstance(1);
    trees.removeInstance(0);
    FoliageRenderProxy third;
    trees.syncClusters(third);
    expect(third.clusters.size() == 3 && second.clusters[2]->instances.size() == 1 &&
        third.clusters[1]->origins.min().x == 3 && trees.instanceAt(2).transform.getTranslation().x == 3,
        "append after publication detaches the cell and empty cells disappear");
    trees.clearInstances();
    FoliageRenderProxy empty;
    trees.syncClusters(empty);
    expect(empty.clusters.empty() && trees.instanceCount() == 0, "clearing vegetation removes all cells");
}

void testFoliageCollection()
{
    FakeBackend backend;
    Mesh meshes[3];
    Material material, shadowMaterial;
    VegetationInfo info("TestTree");
    info.localBounds.update(vec3(-0.25f));
    info.localBounds.update(vec3(0.25f));
    Foliage trees(info);
    for (float x : {-17.f, -0.5f, 0.5f, 1.25f, 2.f, 34.f, 35.f, 99.f, 100.f, 200.f, 201.f})
        trees.addInstance(foliageInstance(x));

    RenderThread worker;
    RenderScene scene;
    RenderQueue queue;
    DrawableView view;
    view.passes = DrawPassType::GBuffer;
    auto publish = [&](bool persistent, bool farLod)
    {
        DrawableFrame frame;
        auto& group = frame.foliage.emplace_back();
        trees.m_isPersistent = persistent;
        trees.syncClusters(group);
        for (int i = 0; i < (farLod ? 3 : 2); ++i)
        {
            auto& lod = group.lods[i];
            lod.castShadow = i < 2;
            lod.sections.push_back({&meshes[i], &material});
        }
        frame.syncResources();
        worker.submit([&] { scene.applyUpdates(frame); }, [] {}, false);
    };
    auto collect = [&](const DrawableView& camera)
    {
        worker.submit([&] { scene.collect(camera, queue); }, [] {}, false);
        std::vector<int> counts;
        for (const auto& command : queue.getList())
            counts.push_back(command.getInstancedMesh()->getInstanceSize());
        return counts;
    };
    publish(false, true);
    expect(collect(view) == std::vector<int>({6, 2, 2}),
        "LOD boundaries at 35 and 100 split a cell, 200 remains visible and 201 is culled");
    publish(true, true);
    expect(collect(view) == std::vector<int>({6, 2, 3}), "persistent plants retain the distant LOD");
    publish(false, false);
    expect(collect(view) == std::vector<int>({6, 4}), "missing LOD falls back without disabling range culling");
    publish(false, true);
    view.frustum.initFrustumFromProjectMatrix(Matrix44());
    expect(collect(view) == std::vector<int>({3}),
        "fully visible and partially visible cells merge, keep touching foliage and reject offscreen siblings");
    DrawableView cascade;
    cascade.type = RenderViewType::Shadow;
    cascade.shadowInstancedMaterial = &shadowMaterial;
    cascade.passes = DrawPassType::Shadow;
    Matrix44 light;
    light.setTranslate(vec3(-35, 0, 0));
    cascade.frustum.initFrustumFromProjectMatrix(light);
    expect(collect(cascade) == std::vector<int>({1, 1}) && queue.getList()[0].getMat() == &shadowMaterial,
        "offscreen trees use the cascade frustum and camera LOD distances");
    light.setTranslate(vec3(-200, 0, 0));
    cascade.frustum.initFrustumFromProjectMatrix(light);
    expect(collect(cascade).empty(), "billboard LOD does not cast shadows");
    expect(collect(view) == std::vector<int>({3}), "independent views do not inherit cascade visibility");

    trees.clearInstances();
    for (int x = -231; x <= 231; x += 3)
        for (int z = -45; z <= 45; z += 5)
            trees.addInstance(foliageInstance(float(x), float(z)));
    publish(false, true);
    for (float x : {-65.f, 0.f, 33.f, 130.f})
    {
        Matrix44 clip;
        clip.setScale(vec3(1.f / 215, 1.f, 1.f / 31));
        clip.setTranslate(vec3(-x / 215, 0, 0));
        view.frustum.initFrustumFromProjectMatrix(clip);
        view.cameraPosition = vec3(x, 3, 0);
        collect(view);
        std::vector<std::tuple<int, float, float>> expected, actual;
        for (size_t i = 0; i < trees.instanceCount(); ++i)
        {
            const auto& instance = trees.instanceAt(i);
            AABB bounds = info.localBounds;
            bounds.transForm(instance.transform);
            const vec3 pos = instance.transform.getTranslation();
            const float distance = pos.distance(view.cameraPosition);
            if (distance <= 200.f && !view.frustum.isOutOfFrustum(bounds))
                expected.emplace_back(distance < 35.f ? 0 : distance < 100.f ? 1 : 2, pos.x, pos.z);
        }
        expect(queue.getList().size() == 3, "all visible cells share three mesh/material batches");
        for (const auto& command : queue.getList())
        {
            const int level = static_cast<int>(command.getMesh() - meshes);
            auto* mesh = command.getInstancedMesh();
            std::vector<InstanceData> uploaded(mesh->getInstanceSize());
            expect(mesh->getInstanceBuf()->bufferId()->copyTo(uploaded.data(), uploaded.size() * sizeof(InstanceData)),
                "read back the fake backend's uploaded foliage batch");
            for (const auto& instance : uploaded)
            {
                const vec3 pos = instance.transform.getTranslation();
                actual.emplace_back(level, pos.x, pos.z);
            }
        }
        std::sort(expected.begin(), expected.end());
        std::sort(actual.begin(), actual.end());
        expect(actual == expected, "cluster culling and LODs match brute-force instance visibility after moving the camera");
    }
}

void testProxyBatches(Model& model, MaterialBinding* shadowMaterial)
{
    DrawableFrame frame;
    RenderScene scene;
    RenderQueue main, other, shadow, gui;
    RenderThread worker;
    DrawableView view, cascade, ui;
    view.passes = DrawPassType::GBuffer | DrawPassType::Transparent;
    view.frustum.initFrustumFromProjectMatrix(Matrix44());
    cascade.type = RenderViewType::Shadow;
    cascade.passes = DrawPassType::Shadow;
    cascade.shadowInstancedMaterial = shadowMaterial;
    cascade.shadowRange.update(vec3(-1, -1, -1));
    cascade.shadowRange.update(vec3(1, 1, 1));
    ui.passes = DrawPassType::GUI;
    ui.view.setTranslate(vec3(5, 0, 0));

    auto* mat = model.getOrCreateMaterialInstance(0);
    DrawableRenderProxy::Section section{model.getMesh(0), mat, mat->weak_from_this().lock(), nullptr};
    for (int i = 0; i < 2; ++i)
    {
        auto& entry = frame.entries.emplace_back();
        entry.proxy = std::make_shared<DrawableRenderProxy>();
        entry.state.bounds = cascade.shadowRange;
        entry.state.world.setTranslate(vec3(0.25f * i, 0, 0));
        entry.state.castShadow = true;
        entry.state.instancing = true;
        entry.state.viewMask = renderViewTypeToMask(RenderViewType::Scene) | renderViewTypeToMask(RenderViewType::Shadow);
        frame.updates.push_back({entry.proxy, {section}});
    }
    auto& particles = frame.entries.emplace_back();
    particles.proxy = std::make_shared<DrawableRenderProxy>();
    particles.state.viewMask = renderViewTypeToMask(RenderViewType::Scene);
    particles.state.drawPassMask = DrawPassType::Transparent;
    particles.state.bounds = cascade.shadowRange;
    particles.instances.emplace_back().transform.setToIdentity();
    frame.updates.push_back({particles.proxy, {section}});

    auto& line = frame.entries.emplace_back();
    line.proxy = std::make_shared<DrawableRenderProxy>();
    line.state.viewMask = renderViewTypeToMask(RenderViewType::Scene);
    line.state.drawPassMask = DrawPassType::Transparent;
    line.state.direct = true;
    line.state.lines = true;
    frame.updates.push_back({line.proxy, {section}});

    auto& group = frame.foliage.emplace_back();
    group.lods[0].sections.push_back(section);
    VegetationInfo info("TestGrass");
    info.localBounds.update(vec3(0));
    Foliage foliage(info);
    foliage.addInstance(foliageInstance(0));
    foliage.syncClusters(group);
    frame.pointLights.push_back({vec3(0), 1.f, vec3(1), cascade.shadowRange});
    std::vector<PointLightRenderProxy> lights, otherLights;
    for (int i = 0; i < 3; ++i)
    {
        auto& item = frame.gui.emplace_back();
        item.mesh = section.mesh;
        item.material = mat;
        item.zOrder = i;
        const float x = i == 1 ? 100.f : 2.f;
        item.bounds.update(vec3(x, 0, 0));
        item.bounds.update(vec3(x + 1, 1, 1));
    }
    DrawableView distant = view;
    distant.cameraPosition = vec3(300, 0, 0);
    distant.view.setTranslate(vec3(-300, 0, 0));
    distant.frustum.initFrustumFromProjectMatrix(distant.view);
    frame.syncResources();
    worker.submit([&]
    {
        scene.applyUpdates(frame);
        scene.collect(view, main);
        scene.collect(distant, other);
        scene.collect(cascade, shadow);
        scene.collectPointLights(view, lights);
        scene.collectPointLights(distant, otherLights);
        scene.collectUICommands(ui, vec2(20, 20), gui);
    }, [] {});
    worker.flush();

    expect(main.getList().size() == 3 && main.getList()[0].primitiveType() == RenderCommand::PrimitiveType::Lines &&
        main.getList()[0].hasDrawPass(DrawPassType::Transparent) &&
        main.getList()[1].getInstancedMesh()->getInstanceSize() == 1 &&
        main.getList()[2].getInstancedMesh()->getInstanceSize() == 3,
        "direct draws precede visible particle draws and merged instance batches");
    expect(other.getList().size() == 1 && lights.size() == 1 && otherLights.empty(),
        "the distant view culls geometry, foliage and lights independently of direct draws");
    expect(shadow.getList().size() == 1 && shadow.getList()[0].getMat() == shadowMaterial &&
        shadow.getList()[0].getInstancedMesh()->getInstanceSize() == 2 &&
        shadow.getList()[0].getInstancedMesh() != main.getList()[2].getInstancedMesh(),
        "each cascade owns an independent batch and uses the instanced shadow material");
    expect(gui.getList().size() == 2 && gui.getList()[0].Zorder() == 0 && gui.getList()[1].Zorder() == 2 &&
        gui.getList()[1].m_transInfo.m_viewMatrix.getTranslation().x == 5, "UI culling preserves layer order and GUI matrices");

    frame.clear();
    frame.syncResources();
    worker.submit([&]
    {
        scene.applyUpdates(frame);
        scene.collect(view, main);
        scene.collectUICommands(ui, vec2(20, 20), gui);
    }, [] {});
    worker.flush();
    expect(main.getList().empty() && gui.getList().empty(), "empty frames discard every previous draw");
}

void testShadowSnapshots(Scene& scene)
{
    Camera* previous = scene.defaultCamera();
    Camera camera;
    camera.setPerspective(60, 1.5f, 0.1f, 250);
    scene.setDefaultCamera(&camera);
    ShadowMap& shadow = *ShadowMap::shared();
    RenderGraph graph;
    const float splits[] = {0.1f, 5.f, 35.f, 250.f};
    for (const vec3 position : {vec3(0, 0, 0), vec3(38, 7, -13)})
    {
        camera.setPos(position);
        shadow.calculateProjectionMatrix();
        for (int i = 0; i < SHADOWMAP_CASCADE_NUM; ++i)
        {
            // Reference the individual cascade interval, independent of the shared corner cache.
            AABB bounds;
            vec3 corners[8];
            int count = 0;
            for (float depth : {splits[i + 1], splits[i]})
            {
                Matrix44 projection = camera.projection();
                vec4 clip = projection * vec4(0, 0, -depth, 1);
                for (float y : {1.f, -1.f})
                for (float x : {-1.f, 1.f})
                {
                    vec4 v = projection.inverted() * vec4(x, y, clip.z / clip.w, 1);
                    corners[count] = vec3(v.x / v.w, v.y / v.w, v.z / v.w);
                    bounds.update((camera.getTransform() * vec4(corners[count++], 1.f)).toVec3());
                }
            }
            const float length = (corners[0] - corners[7]).length() + 20.f;
            vec3 offset = (vec3(length) - (bounds.max() - bounds.min())) * 0.5f;
            // The original AABB includes both the frustum and the padded diagonal.
            offset.x = std::max(0.f, offset.x);
            offset.y = std::max(0.f, offset.y);
            offset.z = 0;
            AABB range = shadow.getPotentialRange(i);
            expect(range.min().distance(bounds.min() - offset) < 0.001f &&
                range.max().distance(bounds.max() + offset) < 0.001f,
                "cached shadow corners preserve each cascade range after camera motion");
            ShadowView cascade(graph, i);
            cascade.collect();
            AABB center, distant;
            center.update(bounds.centre());
            distant.update(bounds.centre() + vec3(10000.f, 0, 0));
            const auto& frustum = cascade.drawableView().frustum;
            expect(!frustum.isOutOfFrustum(center) && frustum.isOutOfFrustum(distant),
                "each shadow view captures its own light frustum for foliage");
        }
    }
    scene.setDefaultCamera(previous);
}

void testSharedModelMaterials()
{
    namespace fs = std::filesystem;
    FakeBackend backend;
    Engine::shared()->setRenderDeviceType(RenderDeviceType::Vulkan_Device);
    const auto directory = fs::temp_directory_path() / ("cube-model-materials-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(directory / "parts");
    fs::create_directories(directory / "HLSL");
    Tfile::shared()->addSearchPath(directory.generic_string() + "/");
    std::ofstream(directory / "HLSL/test.hlsl") << "void VSMain() {} void PSMain() {} void PSAlternate() {}";
    std::ofstream(directory / "base.matdef") << R"({
        "techniques":{"default":{"shaders":{
            "vs":{"path":"HLSL/test.hlsl","entry":"VSMain"},
            "fs":{"path":"HLSL/test.hlsl","entry":"PSMain"}
        }}},
        "property":{"attributes":[{"name":"roughness","type":"float","default":0.3}]}
    })";
    std::ofstream(directory / "parts/tread.png") << "fake texture";
    std::ofstream(directory / "parts/tire.matdef") << R"({
        "base":"../base.matdef","maps":{"DiffuseMap":"./tread.png"},
        "attributes":[{"name":"roughness","type":"float","value":0.7}]
    })";
    std::ofstream(directory / "parts/wheel.matList") << R"({"MaterialList":[{"base":"./tire.matdef"}]})";
    std::ofstream(directory / "parts/hub.matList") << R"({"MaterialList":[
        {"base":"./tire.matdef"},
        {"base":"./tire.matdef","attributes":[{"name":"roughness","type":"float","value":0.1}]}
    ]})";
    std::ofstream(directory / "wheel.tzw") << R"({"MaterialsFileName":"parts/wheel.matList",
        "MeshList":[{"vertices":[],"indices":[],"materialIndex":0}]})";

    std::ofstream(directory / "hub.tzw") << R"({"MaterialsFileName":"parts/hub.matList",
        "MeshList":[{"vertices":[],"indices":[],"materialIndex":0},{"vertices":[],"indices":[],"materialIndex":1}]})";
    std::ofstream(directory / "alternate.matdef") << R"({
        "base":"./base.matdef",
        "techniques":{"default":{"shaders":{
            "fs":{"path":"HLSL/test.hlsl","entry":"PSAlternate"}
        }}}
    })";
    Material* base = Material::getFromFile("base.matdef");
    Material* alternate = Material::getFromFile("alternate.matdef");
    const auto* stages = static_cast<FakeShaderCollection*>(alternate->getProgram()->getDeviceShader());
    expect(stages->vs == ShaderSource{"HLSL/test.hlsl", "VSMain"} &&
        stages->fs == ShaderSource{"HLSL/test.hlsl", "PSAlternate"}, "one source supports two stage entries");
    expect(alternate->getProgram() != base->getProgram() &&
        alternate->getFullDescriptionStr() != base->getFullDescriptionStr(), "shader and pipeline keys include entry names");
    auto* program = alternate->getProgram();
    alternate->reload();
    expect(alternate->getProgram() == program, "material reload retains the selected entry");
    std::ofstream(directory / "invalid.matdef") << R"({
        "base":"./base.matdef","techniques":{"default":{"shaders":{"fs":{"path":"HLSL/test.hlsl"}}}}
    })";
    bool missingEntry = false;
    try { Material::getFromFile("invalid.matdef"); }
    catch(const std::runtime_error& error) { missingEntry = std::string(error.what()).find("fs.entry") != std::string::npos; }
    expect(missingEntry, "missing shader entry reports the field");
    Material* tire = Material::getFromFile("parts/tire.matdef");
    expect(tire->getProgram() == base->getProgram(), "derived definition inherits shader");
    expect(base->getShadingParams()->findVar("roughness")->data.rawData.f == 0.3f, "derived definitions preserve base parameters");
    expect(tire->getShadingParams()->getTex("DiffuseMap") != nullptr, "texture path resolves relative to the defining file");

    Scene scene;
    Camera camera;
    scene.setDefaultCamera(&camera);
    SceneMgr::shared()->setCurrentScene(&scene);
    std::array<std::unique_ptr<Model>, 10> wheels;
    for(size_t i = 0; i < wheels.size(); ++i)
    {
        wheels[i].reset(Model::create("./wheel.tzw", i % 2 == 0));
        wheels[i]->setIsAccpectOcTtree(false); // Standalone test nodes never enter the scene octree.
        expect(wheels[i]->getMatCount() == 1 && wheels[i]->getMat(0) == tire,
            "cached and uncached models share the original slot materials");
        expect(wheels[i]->getMesh(0) == wheels[0]->getMesh(0), "repeated loads share geometry");
    }
    std::unique_ptr<Model> multi(Model::create("hub.tzw"));
    multi->setIsAccpectOcTtree(false);
    auto* hub = multi->getMat(1);
    expect(multi->getMat(0) == tire && multi->getMesh(1)->getMatIndex() == 1 &&
        hub != tire && hub->getShadingParams()->findVar("roughness")->data.rawData.f == 0.1f,
        "inline slot override creates a distinct shared material");
    wheels[1]->setColor(vec4(1, 0, 0, 1));
    RenderQueue queue;
    {
        DrawableFrame frame;
        DrawableView view;
        view.passes = DrawPassType::GBuffer;
        RenderScene renderScene;
        RenderThread worker;
        wheels[1]->syncRenderProxy(frame);
        frame.syncResources();
        worker.submit([&]
        {
            renderScene.applyUpdates(frame);
            renderScene.collect(view, queue);
        }, [] {});
        worker.flush();
    }
    expect(queue.getList().size() == 1 && queue.getList()[0].getMat() == tire->syncRenderProxy().get() &&
        queue.getList()[0].m_transInfo.tint.y == 0 && wheels[2]->getColor().y == 1,
        "model tint reaches the draw without making a material instance");
    auto* custom = wheels[0]->getOrCreateMaterialInstance(0);
    custom->setTex("DiffuseMap", nullptr);
    expect(custom->get("roughness")->data.rawData.f == 0.7f, "reading an inherited value preserves inheritance");
    auto params = custom->syncRenderProxy();
    tire->setDefaultVar("roughness", 0.5f);
    expect(params->getShadingParams()->findVar("roughness")->data.rawData.f == 0.7f,
        "an inherited material value stays frozen during the next logic tick");
    custom->syncRenderProxy();
    expect(params->getShadingParams()->findVar("roughness")->data.rawData.f == 0.5f,
        "the next handoff resolves edited parent parameters");
    expect(custom->getShadingParams()->findVar("roughness")->data.rawData.f == 0.5f,
        "explicit instance inherits edits to values it did not override");
    custom->setVar("roughness", 0.2f);
    expect(params->getShadingParams()->findVar("roughness")->data.rawData.f == 0.5f,
        "a local material edit cannot change an in-flight parameter");
    custom->syncRenderProxy();
    expect(params->getShadingParams()->findVar("roughness")->data.rawData.f == 0.2f,
        "the next handoff refreshes the same material proxy");
    custom->setVar("roughness", 0.5f);
    MaterialInstance isolated;
    isolated.loadFromMaterial(tire);
    isolated.ensureUniqueMaterial()->setDrawPassType(DrawPassType::GBuffer);
    auto isolatedProxy = isolated.syncRenderProxy();
    isolated.ensureUniqueMaterial()->setDrawPassType(DrawPassType::Transparent);
    expect(isolatedProxy->getMaterial()->getDrawPassType() == DrawPassType::GBuffer,
        "changing a local technique preserves the in-flight material definition");
    isolated.syncRenderProxy();
    expect(isolatedProxy->getMaterial()->getDrawPassType() == DrawPassType::Transparent,
        "the next handoff uses the new local definition");
    expect(custom->getTex("DiffuseMap") == nullptr && wheels[1]->getMat(0)->getShadingParams()->getTex("DiffuseMap") != nullptr,
        "an explicit texture override is local");
    expect(wheels[0]->getOrCreateMaterialInstance(0) == custom, "repeated local edits keep the same instance");
    std::unique_ptr<Model> later(Model::create("wheel.tzw", true));
    later->setIsAccpectOcTtree(false);
    expect(later->getMat(0) == tire, "a local edit cannot contaminate a later cache hit");
    wheels[2]->setSlotMaterial(0, custom);
    wheels[0]->setSlotMaterial(0, tire);
    expect(wheels[2]->getMat(0)->getShadingParams()->getTex("DiffuseMap") == nullptr,
        "an instance explicitly shared with another model survives detaching its original slot");
    testModelProxyFrames(*multi, alternate);
    {
        DrawableFrame frame;
        RenderQueue queue;
        DrawableView view;
        view.passes = DrawPassType::GBuffer;
        RenderScene renderScene;
        auto* local = later->getOrCreateMaterialInstance(0);
        std::weak_ptr<MaterialInstance> material = local->weak_from_this();
        later->syncRenderProxy(frame);
        later.reset();
        expect(!material.expired(), "a sealed frame must retain local bindings after the model is destroyed");
        RenderThread worker;
        frame.syncResources();
        worker.submit([&]
        {
            renderScene.applyUpdates(frame);
            renderScene.collect(view, queue);
        }, [] {});
        worker.flush();
        std::weak_ptr<MaterialRenderProxy> binding = local->syncRenderProxy();
        expect(queue.getList().size() == 1 && queue.getList()[0].getMat() == binding.lock().get(),
            "a proxy must resolve without the model");
        std::weak_ptr<DrawableRenderProxy> proxy = frame.entries.at(0).proxy;
        frame.clear();
        expect(!proxy.expired(), "RenderScene owns live proxies between frame handoffs");
        frame.syncResources();
        worker.submit([&] { renderScene.applyUpdates(frame); }, [] {});
        worker.flush();
        expect(proxy.expired() && material.expired() && queue.getList()[0].getMat() == binding.lock().get(),
            "a draw can outlive its proxy and keep its own material binding");
        queue.clearCommands();
        expect(binding.expired(), "clearing the last command releases its render material");
    }
    testShadowSnapshots(scene);
    testRenderSceneCollection(scene, alternate);
    testProxyBatches(*multi, alternate);
    std::ofstream(directory / "cycle.matdef") << R"({"base":"./cycle.matdef"})";
    bool rejected = false;
    try { Material::getFromFile("cycle.matdef"); }
    catch(const std::runtime_error&) { rejected = true; }
    expect(rejected, "cyclic material definitions are rejected");
    fs::remove_all(directory);
}

RenderGraphResourceDesc textureDesc(const std::string& name)
{
	RenderGraphResourceDesc desc;
	desc.name = name;
	desc.format = ImageFormat::RGBA8_UNorm;
	desc.role = TextureRoleEnum::AS_COLOR;
	desc.size = vec2(64.0f, 64.0f);
	desc.initialColorLayout = RenderGraphResourceLayout::ShaderRead;
	return desc;
}

RenderGraphResourceHandle importTexture(RenderGraph& graph, FakeTexture& texture, const std::string& name)
{
	return graph.importTexture(textureDesc(name), &texture);
}

RenderGraphNode addReadRoot(RenderGraph& graph, RenderGraphResourceHandle resource, const std::string& name = "Root")
{
	RenderGraphPassDesc desc;
	desc.name = name;
	desc.readColor(resource);
	return graph.addExternalNode(desc);
}

void testHiZ()
{
    RenderSettings settings;
    settings.setOcclusionCullingEnabled(false);
    settings.setSSREnabled(false);
    settings.setGIEnabled(true);
    settings.setGIMethod(GIMethod::SDFGI);
    expect(!settings.needsHiZ(), "SDFGI alone has no screen-space Hi-Z dependency");
    settings.setGIMethod(GIMethod::SSGI);
    expect(settings.needsHiZ(), "SSGI alone requests Hi-Z");
    settings.setGIEnabled(false);
    settings.setSSREnabled(true);
    expect(settings.needsHiZ(), "SSR alone requests Hi-Z");
    settings.setSSREnabled(false);
    settings.setOcclusionCullingEnabled(true);
    expect(settings.needsHiZ(), "occlusion culling alone requests Hi-Z");

    FakeBackend backend;
    DeviceCommandList list;
    DeviceTextureReadback result;
    FakeTexture color;
    color.m_metaInfo.width = 3;
    color.m_metaInfo.height = 2;
    color.m_metaInfo.m_imageFormat = ImageFormat::RGBA16_Float;
    list.startRecord();
    expect(!list.readbackTexture(&color, result), "sample-only images cannot be transferred");
    color.setTextureUsage(TextureUsageEnum::SAMPLE_AND_ATTACHMENT);
    expect(list.readbackTexture(&color, result) && !list.readbackTexture(&color, result),
        "one outstanding transfer per destination");
    list.endRecord();
    uint8_t pixels[48]{};
    expect(!result.isReady() && !result.copyTo(pixels, sizeof(pixels)), "recording does not imply GPU completion");
    list.completeReadbacks();
    expect(result.isReady() && result.byteSize() == sizeof(pixels) && !result.copyTo(pixels, 47) &&
        result.copyTo(pixels, sizeof(pixels)), "readback respects pixel format and caller capacity");

    HiZ hiZ;
    RenderGraph graph;
    FakeTexture depth;
    depth.setTextureRole(TextureRoleEnum::AS_DEPTH);
    auto desc = textureDesc("Depth");
    desc.role = TextureRoleEnum::AS_DEPTH;
    desc.format = ImageFormat::D24_UNorm_S8_UInt;
    desc.size = vec2(257, 129);
    desc.initialDepthLayout = RenderGraphResourceLayout::DepthRead;
    auto handle = graph.importTexture(desc, &depth);
    RenderViewData view;
    auto proxy = std::make_shared<DrawableRenderProxy>();
    proxy->state.bounds.update(vec3(-0.12f, -0.25f, 0.6f));
    proxy->state.bounds.update(vec3(0.12f, 0.25f, 0.7f));
    auto frame = [&](float z, bool readback = true, int hole = -1, float cameraMotion = 0.f)
    {
        graph.beginBuild();
        RenderGraphPassDesc input;
        input.name = "GBuffer";
        input.readDepth(handle);
        auto gBuffer = graph.addExternalNode(input).withOutput("depth", handle);
        auto node = hiZ.buildRenderGraph(graph, gBuffer, 0, view, readback);
        auto root = addReadRoot(graph, hiZ.texture()).dependsOn(node);
        std::string message;
        list.startRecord();
        RenderGraphContext context(&list, nullptr, nullptr);
        if (!graph.compile(root, &message) || !graph.execute(context, &message))
            throw std::runtime_error(message);
        list.endRecord();
        int copies = 0;
        for (const auto& command : list.commands())
        {
            if (const auto* copy = std::get_if<DeviceCommandList::ReadbackTexture>(&command))
            {
                ++copies;
                expect(copy->source->m_metaInfo.width == 17 && copy->source->m_metaInfo.height == 21,
                    "ceil reduction preserves partial tiles on odd extents");
                std::vector<float> values(copy->destination->getSize() / sizeof(float), z);
                if (hole >= 0) values.at(hole) = 1.f;
                copy->destination->allocate(values.data(), values.size() * sizeof(float));
            }
        }
        expect(copies == int(readback), "only CPU culling records a single transfer");
        list.completeReadbacks();
        view.cameraPosition.x += cameraMotion;
        hiZ.beginFrame(view, readback);
        return hiZ.shouldCull(proxy);
    };
    expect(!hiZ.shouldCull(proxy), "no history on first frame");
    expect(!frame(0.2f) && !hiZ.shouldCull(proxy) && !frame(0.2f) && frame(0.2f),
        "N and N+1 draw, repeated query does not count twice, N+2 culls");
    Material material;
    proxy->sections.push_back({nullptr, &material});
    proxy->sections.back().materialProxy = material.syncRenderProxy();
    proxy->state.viewMask = renderViewTypeToMask(RenderViewType::Scene) | renderViewTypeToMask(RenderViewType::Shadow);
    proxy->state.castShadow = true;
    RenderScene scene;
    DrawableFrame drawables;
    drawables.entries.push_back({proxy, proxy->state});
    scene.applyUpdates(drawables);
    RenderThread worker;
    auto submitted = [&](bool shadow)
    {
        DrawableView camera;
        camera.hiZ = &hiZ;
        camera.type = shadow ? RenderViewType::Shadow : RenderViewType::Scene;
        camera.passes = shadow ? DrawPassType::Shadow : DrawPassType::GBuffer | DrawPassType::Transparent;
        camera.frustum.initFrustumFromProjectMatrix(Matrix44());
        camera.shadowRange.update(vec3(-1.f));
        camera.shadowRange.update(vec3(1.f));
        camera.shadowMaterial = &material;
        camera.shadowInstancedMaterial = &material;
        RenderQueue queue;
        worker.submit([&] { scene.collect(camera, queue); }, [] {}, false);
        return queue.getList().size();
    };
    expect(submitted(false) == 0 && submitted(true) == 1, "occlusion skips the scene command but not the shadow caster");
    proxy->state.drawPassMask = DrawPassType::Transparent;
    expect(submitted(false) == 1, "transparent submissions bypass Hi-Z");
    proxy->state.drawPassMask = DrawPassType::GBuffer;
    proxy->state.outlineEnabled = true;
    expect(submitted(false) == 1, "outlined objects remain available to the outline pass");
    proxy->state.outlineEnabled = false;
    expect(!frame(0.2f, true, 4 * 17 + 8), "a single uncovered interior tile restores visibility immediately");
    expect(submitted(false) == 1, "visibility restores the scene command on the same frame");
    Mesh treeMesh;
    VegetationInfo info("OcclusionTree");
    info.localBounds = proxy->state.bounds;
    Foliage trees(info);
    trees.addInstance(foliageInstance(0));
    auto publishTrees = [&]
    {
        DrawableFrame treeFrame;
        auto& group = treeFrame.foliage.emplace_back();
        trees.syncClusters(group);
        group.lods[0].castShadow = true;
        group.lods[0].sections.push_back({&treeMesh, &material});
        treeFrame.syncResources();
        scene.applyUpdates(treeFrame);
    };
    publishTrees();
    frame(0.2f);
    expect(submitted(false) == 1, "first occluded cluster still draws");
    publishTrees();
    frame(0.2f);
    expect(submitted(false) == 1, "second occluded cluster still draws");
    frame(0.2f);
    expect(submitted(false) == 0 && submitted(true) == 1, "Hi-Z skips a cluster only for the scene view");
    trees.addInstance(foliageInstance(0.1f));
    publishTrees();
    expect(submitted(false) == 1, "editing a cluster resets its occlusion history");
    frame(1.f);
    expect(!frame(0.2f) && !frame(0.2f) && frame(0.2f), "visibility resets the consecutive tick count");
    expect(!frame(0.6f), "equal depth never self-occludes");
    proxy->state.bounds.setMin(vec3(-0.8f, -0.8f, 0.6f));
    proxy->state.bounds.setMax(vec3(0.8f, 0.8f, 0.7f));
    expect(!frame(0.2f) && !frame(0.2f) && frame(0.2f), "large bounds use coarser levels");
    expect(!frame(0.2f, true, (9 + 5 + 1) * 17 + 1), "coarser level includes a hole in the footprint");
    proxy->state.bounds.setMax(vec3(0.1f, 0.1f, 0.7f));
    proxy->state.bounds.setMin(vec3(-0.1f, -0.1f, -0.1f));
    expect(!frame(0.2f) && !frame(0.2f) && !frame(0.2f), "near plane crossings stay visible");
    proxy->state.bounds.setMin(vec3(-0.1f, -0.1f, 0.6f));
    expect(!frame(0.2f) && !frame(0.2f) && !frame(0.2f, false) && !frame(0.2f),
        "GPU-only frames discard culling history");
    expect(!frame(0.2f) && frame(0.2f), "readback resumes");
    expect(!frame(0.2f, true, -1, 10.f) && !frame(0.2f) && !frame(0.2f) && frame(0.2f),
        "a camera cut rejects stale depth and restarts the entire delay");
    hiZ.resize(graph, vec2(320, 240));
    expect(!hiZ.shouldCull(proxy), "resizing invalidates the previous projection and tick count");
}

void testTypedResourceHandles()
{
    FakeBackend backend;
    RenderGraph graph;
    FakeTexture texture;
    auto handle = importTexture(graph, texture, "TypedTexture");
    expect(handle->type() == RenderGraphResourceKind::Texture && handle->get<DeviceTexture>() == &texture,
        "resource exposes its type and borrowed device object");
    expect(handle->get<DeviceFrameBuffer>() == nullptr, "resource type mismatch must return null");
    FakeFrameBuffer buffer({&texture});
    auto frame = graph.importFrameBuffer(textureDesc("TypedFrame"), &buffer);
    expect(frame->get<DeviceFrameBuffer>() == &buffer && frame->get<DeviceTexture>() == nullptr,
        "framebuffer resources expose only their matching device type");
    // Force registry growth; a handle must resolve the resource rather than cache a vector element address.
    for(int i = 0; i < 64; ++i) graph.createTexture(textureDesc("Scratch"));
    expect(handle->get<DeviceTexture>() == &texture, "resource handles survive registry reallocation");
    RenderGraph other;
    expect(other.resource(handle) == nullptr, "a foreign graph must reject the handle");
    graph.clearResources();
    auto replacement = importTexture(graph, texture, "Replacement");
    expect(replacement.isValid() && !handle.isValid() && handle->type() == RenderGraphResourceKind::Invalid
        && handle->get<DeviceTexture>() == nullptr, "clearing resources invalidates old handles even when indices are reused");
    expect(RenderGraphResourceHandle::invalid()->get<DeviceTexture>() == nullptr,
        "invalid resource handles safely resolve to null device objects");
}

void testOwnedEmptyTexture()
{
    FakeBackend backend;
    RenderGraph graph;
    auto desc = textureDesc("BloomScratch");
    desc.format = ImageFormat::RGBA16_Float;
    auto scratch = graph.createTexture(desc);
    expect(scratch.isValid() && backend.lastTextureDesc.format == ImageFormat::RGBA16_Float,
        "empty texture factory must preserve the requested HDR format");
    expect(graph.resource(scratch)->ownsTexture && !graph.resource(scratch)->contentsInitialized,
        "graph owns empty textures without pretending their contents are initialized");
    auto read = addReadRoot(graph, scratch);
    std::string message;
    expect(!graph.compile(read, &message), "empty texture must reject reads before its first write");
    graph.beginBuild();
    FakeTexture source;
    auto sourceHandle = importTexture(graph, source, "Source");
    auto copy = graph.addBlitNode("Initialize", sourceHandle, scratch);
    auto root = addReadRoot(graph, scratch).dependsOn(copy);
    expect(graph.compile(root, &message), "first write then read must compile: " + message);
    FakeRenderCommand command;
    RenderGraphContext context(&command, nullptr, nullptr);
    expect(graph.execute(context, &message), "empty texture initialization must execute: " + message);
    bool initializedFromUndefined = false;
    for(const auto& barrier : command.barriers)
    {
        if(barrier.texture == scratch->get<DeviceTexture>()
            && barrier.before.layout == DeviceTextureLayout::Undefined
            && barrier.before.usage == DeviceTextureUsage::None
            && barrier.after.layout == DeviceTextureLayout::TransferDst) initializedFromUndefined = true;
    }
    expect(initializedFromUndefined, "first GPU write must transition the new texture from Undefined");
    graph.clearResources();
    expect(backend.destroyedTextures == 1, "clearing graph must destroy owned texture exactly once");
    graph.clearResources();
    expect(backend.destroyedTextures == 1, "repeated clear must not destroy borrowed or already released textures");

    backend.setFrameWait([] {});
    desc.depth = 0;
    expect(!graph.createTexture(desc).isValid(), "volume depth cannot be zero");
    desc.depth = 17;
    desc.format = ImageFormat::R32_UInt;
    desc.usage = TextureUsageEnum::SAMPLE_AND_STORAGE;
    auto resized = graph.createTexture(desc);
    expect(backend.lastTextureDesc.depth == 17 && backend.lastTextureDesc.usage == desc.usage &&
        backend.lastTextureDesc.format == desc.format && ImageFormatGetSize(desc.format) == 4,
        "storage volume must preserve format, usage and depth");
    auto* oldTexture = resized->get<DeviceTexture>();
    importTexture(graph, source, "Borrowed");
    graph.resizeOwnedTexture(resized, vec2(91, 73));
    expect(backend.lastTextureDesc.depth == 17, "resizing a volume must preserve its depth");
    graph.resizeOwnedTexture(resized, vec2(91, 73), 31);
    expect(backend.lastTextureDesc.depth == 31 && resized->desc.depth == 31, "volume depth can change independently");
    expect(oldTexture != resized->get<DeviceTexture>() && backend.destroyedTextures == 1,
        "resizing preserves the previous frame's texture until handoff");
    graph.clearResources();
    expect(backend.destroyedTextures == 1, "clearing a live graph only retires its owned textures");
    backend.releaseRetiredResources();
    expect(backend.destroyedTextures == 4, "the old and replacement textures retire once while borrowed textures survive");
    backend.setFrameWait({});
}

void testNeutralStageAndUniformUpload()
{
    FakeBackend backend;
    RenderGraph graph;
    FakeTexture color;
    FakeFrameBuffer frameBuffer({&color});
    auto target = graph.importFrameBuffer(textureDesc("UniformTarget"), &frameBuffer);
    RenderGraphRasterPassDesc desc;
    desc.name = "UniformUploads";
    desc.frameBufferResource = target;
    desc.attachments = {{ImageFormat::RGBA8_UNorm, false}};
    desc.opType = DeviceRenderPass::OpType::LOADCLEAR_AND_STORE;
    MaterialInstance material;
    desc.material = &material;
    RenderGraphPassDesc accesses;
    accesses.writeColor(graph.colorAttachment(target));
    desc.resourceAccesses = accesses.resourceAccesses;
    auto node = graph.addFullscreenNode(desc, [](RenderGraphPassContext& context)
    {
        uint32_t value = 17;
        expect(context.bindItemUniform(3, &value, sizeof(value)), "first uniform upload must succeed");
        value = 29;
        expect(context.bindItemUniform(3, &value, sizeof(value)), "second draw gets its own uploaded value");
        expect(!context.bindItemUniform(3, nullptr, sizeof(value)), "null uniforms must be rejected");
        expect(!context.bindItemUniform(3, &value, 0), "empty uniforms must be rejected");
    });
    std::string message;
    expect(graph.compile(node, &message), "neutral full-screen pass must compile: " + message);
    FakeRenderCommand command;
    RenderGraphContext context(&command, nullptr, nullptr);
    expect(graph.execute(context, &message), "common stage must work with a non-Vulkan backend: " + message);
    auto stage = backend.stages.back();
    expect(stage->uniformUploads.size() == 2 && stage->uniformBindings == std::vector<int>({3, 3}),
        "uniform bindings must reach the backend once per valid upload");
    if(stage->uniformUploads.size() == 2)
    {
        uint32_t first = 0, second = 0;
        std::memcpy(&first, stage->uniformUploads[0].data(), sizeof(first));
        std::memcpy(&second, stage->uniformUploads[1].data(), sizeof(second));
        expect(first == 17 && second == 29, "uploads must snapshot CPU data rather than retain stack pointers");
    }
}

void testBasicImageFormats()
{
    expect(ImageFormatGetSize(ImageFormat::RGB8_UNorm) == 3
        && ImageFormatGetSize(ImageFormat::RGBA8_UNorm) == 4
        && ImageFormatGetSize(ImageFormat::RGB16_UNorm) == 6
        && ImageFormatGetSize(ImageFormat::RGBA16_Float) == 8, "RGB/RGBA byte sizes must preserve channel precision");
    expect(ImageFormatGetSize(ImageFormat::D16_UNorm) == 2
        && ImageFormatGetSize(ImageFormat::D32_Float) == 4, "D16 and D32 must report their actual byte sizes");
    expect(ImageFormatIsDepth(ImageFormat::D16_UNorm) && ImageFormatIsDepth(ImageFormat::D32_Float)
        && !ImageFormatHasStencil(ImageFormat::D16_UNorm) && !ImageFormatHasStencil(ImageFormat::D32_Float)
        && ImageFormatHasStencil(ImageFormat::D24_UNorm_S8_UInt), "depth-only formats must not acquire a stencil aspect");
}

void testDependencyCycle()
{
	RenderGraph graph;
	RenderGraphPassDesc firstDesc;
	firstDesc.name = "First";
	RenderGraphPassDesc secondDesc;
	secondDesc.name = "Second";
	auto first = graph.addExternalNode(firstDesc);
	auto second = graph.addExternalNode(secondDesc);
	first.dependsOn(second);
	second.dependsOn(first);
	std::string message;
	expect(!graph.compile(first, &message), "dependency cycle must fail compilation");
	expect(message.find("cycle") != std::string::npos, "cycle error should identify the cycle");
}

void testInvalidResourceHandle()
{
	RenderGraph graph;
	auto root = addReadRoot(graph, RenderGraphResourceHandle::invalid());
	std::string message;
	expect(!graph.compile(root, &message), "invalid resource handle must fail compilation");
	expect(message.find("invalid resource handle") != std::string::npos, "invalid handle error should be actionable");
}

void testGraphOwnedReadBeforeWrite()
{
	RenderGraph graph;
	FakeTexture texture;
	auto resource = importTexture(graph, texture, "Owned");
	RenderGraphTestAccess::markGraphOwnedAndUninitialized(graph, resource);
	auto root = addReadRoot(graph, resource);
	std::string message;
	expect(!graph.compile(root, &message), "graph-owned read before write must fail compilation");
	expect(message.find("before any reachable writer") != std::string::npos, "read-before-write error should identify the missing writer");
}

void testMissingRawDependency()
{
	RenderGraph graph;
	FakeTexture source;
	FakeTexture shared;
	FakeTexture output;
	auto sourceHandle = importTexture(graph, source, "Source");
	auto sharedHandle = importTexture(graph, shared, "Shared");
	auto outputHandle = importTexture(graph, output, "Output");
	auto writer = graph.addBlitNode("Writer", sourceHandle, sharedHandle);
	auto reader = graph.addBlitNode("Reader", sharedHandle, outputHandle);
	auto root = addReadRoot(graph, outputHandle);
	root.dependsOn(writer);
	root.dependsOn(reader);
	std::string message;
	expect(!graph.compile(root, &message), "RAW hazard without a dependency path must fail compilation");
	expect(message.find("after writer") != std::string::npos, "RAW error should identify the prior writer");
}

void testMissingWarDependency()
{
	RenderGraph graph;
	FakeTexture shared;
	FakeTexture readOutput;
	FakeTexture writeSource;
	auto sharedHandle = importTexture(graph, shared, "Shared");
	auto readOutputHandle = importTexture(graph, readOutput, "ReadOutput");
	auto writeSourceHandle = importTexture(graph, writeSource, "WriteSource");
	auto reader = graph.addBlitNode("Reader", sharedHandle, readOutputHandle);
	auto writer = graph.addBlitNode("Writer", writeSourceHandle, sharedHandle);
	auto root = addReadRoot(graph, readOutputHandle);
	root.dependsOn(reader);
	root.dependsOn(writer);
	std::string message;
	expect(!graph.compile(root, &message), "WAR hazard without a dependency path must fail compilation");
	expect(message.find("after reader") != std::string::npos, "WAR error should identify the prior reader");
}

void testMissingWawDependency()
{
	RenderGraph graph;
	FakeTexture firstSource;
	FakeTexture secondSource;
	FakeTexture shared;
	auto firstSourceHandle = importTexture(graph, firstSource, "FirstSource");
	auto secondSourceHandle = importTexture(graph, secondSource, "SecondSource");
	auto sharedHandle = importTexture(graph, shared, "Shared");
	auto firstWriter = graph.addBlitNode("FirstWriter", firstSourceHandle, sharedHandle);
	auto secondWriter = graph.addBlitNode("SecondWriter", secondSourceHandle, sharedHandle);
	auto root = addReadRoot(graph, sharedHandle);
	root.dependsOn(firstWriter);
	root.dependsOn(secondWriter);
	std::string message;
	expect(!graph.compile(root, &message), "WAW hazard without a dependency path must fail compilation");
	expect(message.find("after writer") != std::string::npos, "WAW error should identify the prior writer");
}

void testLegalExplicitDependencyChain()
{
	RenderGraph graph;
	FakeTexture source;
	FakeTexture shared;
	FakeTexture output;
	auto sourceHandle = importTexture(graph, source, "Source");
	auto sharedHandle = importTexture(graph, shared, "Shared");
	auto outputHandle = importTexture(graph, output, "Output");
	auto writer = graph.addBlitNode("Writer", sourceHandle, sharedHandle);
	auto reader = graph.addBlitNode("Reader", sharedHandle, outputHandle);
	reader.dependsOn(writer);
	std::string message;
	expect(graph.compile(reader, &message), "explicit RAW dependency chain should compile");
}

void testExecuteRequiresSuccessfulCompile()
{
	RenderGraph graph;
	FakeTexture source;
	FakeTexture destination;
	auto sourceHandle = importTexture(graph, source, "Source");
	auto destinationHandle = importTexture(graph, destination, "Destination");
	graph.addBlitNode("Blit", sourceHandle, destinationHandle);
	FakeRenderCommand command;
	RenderGraphContext context(&command, nullptr, nullptr);
	std::string message;
	expect(!graph.execute(context, &message), "execute must reject a graph that was not compiled successfully");
	expect(command.blits.empty(), "uncompiled graph must not execute passes in insertion order");
}

void testAttachmentIdentityAndConflict()
{
	RenderGraph graph;
	FakeTexture shared;
	FakeFrameBuffer firstFrameBuffer({&shared});
	FakeFrameBuffer secondFrameBuffer({&shared});
	auto firstDesc = textureDesc("FirstFrameBuffer");
	auto secondDesc = textureDesc("SecondFrameBuffer");
	auto first = graph.importFrameBuffer(firstDesc, &firstFrameBuffer);
	auto second = graph.importFrameBuffer(secondDesc, &secondFrameBuffer);
	auto firstColor = graph.colorAttachment(first);
	auto secondColor = graph.colorAttachment(second);
	expect(firstColor.isValid() && secondColor.isValid(), "framebuffer color attachments should be addressable");
	expect(firstColor.index() == secondColor.index(), "shared DeviceTexture pointer must reuse one resource identity");

	auto conflictDesc = textureDesc("ConflictingDepthImport");
	conflictDesc.role = TextureRoleEnum::AS_DEPTH;
	conflictDesc.format = ImageFormat::D16_UNorm;
	auto conflict = graph.importTexture(conflictDesc, &shared);
	expect(!conflict.isValid(), "conflicting import metadata must be rejected");
	auto root = addReadRoot(graph, firstColor);
	std::string message;
	expect(!graph.compile(root, &message), "a conflicting duplicate import must make compilation fail");
	expect(message.find("conflicting metadata") != std::string::npos, "compile error should retain the import conflict");
}

void testImportedFrameBufferRebind()
{
	RenderGraph graph;
	FakeTexture oldTexture;
	FakeTexture newTexture;
	FakeFrameBuffer oldFrameBuffer({&oldTexture}, nullptr, vec2(64.0f, 64.0f));
	FakeFrameBuffer newFrameBuffer({&newTexture}, nullptr, vec2(128.0f, 96.0f));
	auto frameBufferHandle = graph.importFrameBuffer(textureDesc("ImportedFrameBuffer"), &oldFrameBuffer);
	auto colorHandle = graph.colorAttachment(frameBufferHandle);
	expect(graph.rebindImportedFrameBuffer(frameBufferHandle, &newFrameBuffer, RenderGraphResourceLayout::ShaderRead),
		"imported framebuffer with the same attachment shape should rebind");
	expect(graph.colorAttachment(frameBufferHandle).index() == colorHandle.index(), "rebind must preserve attachment handles");
	expect(colorHandle->get<DeviceTexture>() == &newTexture, "rebind must update the attachment texture pointer");
	auto frameBufferResource = graph.resource(frameBufferHandle);
	auto colorResource = graph.resource(colorHandle);
	expect(frameBufferResource && frameBufferResource->desc.size.x == 128 && frameBufferResource->desc.size.y == 96,
		"rebind must update framebuffer dimensions");
	expect(colorResource && colorResource->desc.size.x == 128 && colorResource->desc.size.y == 96,
		"rebind must update attachment dimensions");
}

void testRejectedBarrierDoesNotAdvanceState()
{
	RenderGraph graph;
	FakeTexture source;
	FakeTexture destination;
	auto sourceHandle = importTexture(graph, source, "Source");
	auto destinationHandle = importTexture(graph, destination, "Destination");
	auto blit = graph.addBlitNode("Blit", sourceHandle, destinationHandle);
	std::string message;
	expect(graph.compile(blit, &message), "barrier rejection test graph should compile");
	auto initialState = RenderGraphTestAccess::colorState(graph, sourceHandle);
	FakeRenderCommand command;
	command.acceptBarriers = false;
	RenderGraphContext context(&command, nullptr, nullptr);
	expect(!graph.execute(context, &message), "backend barrier rejection must fail graph execution");
	auto finalState = RenderGraphTestAccess::colorState(graph, sourceHandle);
	expect(finalState.layout == initialState.layout && finalState.usage == initialState.usage,
		"logical resource state must not advance when the backend rejects a barrier");
}

void testSameLayoutWriteBarrier()
{
	RenderGraph graph;
	FakeTexture firstSource;
	FakeTexture secondSource;
	FakeTexture destination;
	auto firstSourceHandle = importTexture(graph, firstSource, "FirstSource");
	auto secondSourceHandle = importTexture(graph, secondSource, "SecondSource");
	auto destinationHandle = importTexture(graph, destination, "Destination");
	auto first = graph.addBlitNode("FirstWrite", firstSourceHandle, destinationHandle);
	auto second = graph.addBlitNode("SecondWrite", secondSourceHandle, destinationHandle);
	second.dependsOn(first);
	std::string message;
	expect(graph.compile(second, &message), "dependent consecutive writes should compile");

	FakeRenderCommand command;
	RenderGraphContext context(&command, nullptr, nullptr);
	expect(graph.execute(context, &message), "GPU-independent execution plan should succeed with a supporting backend command");
	bool foundSameLayoutWriteBarrier = false;
	for(const auto& barrier : command.barriers)
	{
		if(barrier.texture == &destination
			&& barrier.before.layout == DeviceTextureLayout::TransferDst
			&& barrier.after.layout == DeviceTextureLayout::TransferDst
			&& barrier.before.usage == DeviceTextureUsage::TransferWrite
			&& barrier.after.usage == DeviceTextureUsage::TransferWrite)
		{
			foundSameLayoutWriteBarrier = true;
			break;
		}
	}
	expect(foundSameLayoutWriteBarrier, "same-layout consecutive writes must emit a memory barrier");
}
void testConflictingAccessDeclarations()
{
	for(bool readWriteConflict : {false, true})
	{
		RenderGraph graph;
		FakeTexture source;
		FakeTexture destination;
		auto sourceHandle = importTexture(graph, source, "Source");
		auto destinationHandle = importTexture(graph, destination, "Destination");
		auto root = graph.addBlitNode("Blit", sourceHandle, destinationHandle);
		auto& pass = RenderGraphTestAccess::pass(graph, root);
		if(readWriteConflict)
		{
			pass.readWriteColor(destinationHandle);
		}
		else
		{
			pass.readStorageImage(sourceHandle);
		}
		std::string message;
		expect(!graph.compile(root, &message), "incompatible accesses within one pass must fail compilation");
		expect(message.find("conflicting accesses") != std::string::npos, "conflict diagnostic must include read-write and incompatible read-only accesses");
	}

	RenderGraph graph;
	FakeTexture source;
	auto sourceHandle = importTexture(graph, source, "Source");
	RenderGraphPassDesc desc;
	desc.name = "DuplicateRead";
	desc.readColor(sourceHandle).readColor(sourceHandle);
	expect(graph.compile(graph.addExternalNode(desc)), "identical read-only declarations should remain valid");
}

void testUnknownStateAndIncompatibleBeforeLayout()
{
	RenderGraph graph;
	FakeTexture source;
	auto desc = textureDesc("UnknownState");
	desc.initialColorLayout = RenderGraphResourceLayout::Unknown;
	auto sourceHandle = graph.importTexture(desc, &source);
	auto root = addReadRoot(graph, sourceHandle);
	std::string message;
	expect(!graph.compile(root, &message), "unknown initial layout must not be silently promoted to a known state");
	expect(message.find("unknown initial state") != std::string::npos, "unknown initial state must have a diagnostic");

	graph.setResourceLayout(sourceHandle, RenderGraphResourceLayout::ShaderRead);
	RenderGraphTestAccess::pass(graph, root).resourceAccesses[0].beforeLayout = RenderGraphResourceLayout::General;
	expect(!graph.compile(root, &message), "before layout contradicting the access type must be rejected");
	expect(message.find("incompatible before layout") != std::string::npos, "before layout mismatch must have a diagnostic");
}

void testExplicitReadFinalLayout()
{
	RenderGraph graph;
	FakeTexture source;
	auto sourceHandle = importTexture(graph, source, "Source");
	auto root = addReadRoot(graph, sourceHandle);
	RenderGraphTestAccess::pass(graph, root).resourceAccesses[0].afterLayout = RenderGraphResourceLayout::TransferSrc;
	expect(graph.compile(root), "read with explicit final layout should compile");
	FakeRenderCommand command;
	RenderGraphContext context(&command, nullptr, nullptr);
	expect(graph.execute(context), "read with explicit final layout should execute");
	expect(command.barriers.size() == 1 && command.barriers.back().after.layout == DeviceTextureLayout::TransferSrc,
		"read access must honor an explicitly requested final layout");
}

void testWriteWithoutExplicitFinalLayout()
{
	RenderGraph graph;
	FakeTexture source;
	FakeTexture destination;
	auto sourceHandle = importTexture(graph, source, "Source");
	auto destinationHandle = importTexture(graph, destination, "Destination");
	RenderGraphTestAccess::markGraphOwnedAndUninitialized(graph, destinationHandle);
	auto root = graph.addBlitNode("Blit", sourceHandle, destinationHandle);
	RenderGraphTestAccess::pass(graph, root).resourceAccesses[1].afterLayout = RenderGraphResourceLayout::Unknown;
	expect(graph.compile(root), "write without an explicit final layout should compile");
	FakeRenderCommand command;
	RenderGraphContext context(&command, nullptr, nullptr);
	expect(graph.execute(context), "write without an explicit final layout should execute");
	expect(graph.resource(destinationHandle)->contentsInitialized, "successful writes must initialize contents even without a final transition");
	expect(RenderGraphTestAccess::colorState(graph, destinationHandle).layout == DeviceTextureLayout::TransferDst,
		"omitted final layout must retain the access layout");
}

void testRebindRejectsSharedAndDuplicateAttachments()
{
	RenderGraph graph;
	FakeTexture shared;
	FakeTexture replacement;
	FakeFrameBuffer first({&shared});
	FakeFrameBuffer second({&shared});
	FakeFrameBuffer rebound({&replacement});
	auto firstHandle = graph.importFrameBuffer(textureDesc("First"), &first);
	auto secondHandle = graph.importFrameBuffer(textureDesc("Second"), &second);
	auto color = graph.colorAttachment(firstHandle);
	auto root = addReadRoot(graph, color);
	expect(graph.compile(root), "graph using shared imported attachments should compile");
	expect(!graph.rebindImportedFrameBuffer(firstHandle, &rebound, RenderGraphResourceLayout::ShaderRead),
		"rebind must reject replacing an attachment shared by another framebuffer");
	expect(graph.colorAttachment(secondHandle)->get<DeviceTexture>() == &shared && firstHandle->get<DeviceFrameBuffer>() == &first,
		"failed shared rebind must leave all original bindings intact");
	FakeRenderCommand command;
	RenderGraphContext context(&command, nullptr, nullptr);
	expect(graph.execute(context), "failed rebind must preserve the compiled graph");

	FakeTexture other;
	FakeFrameBuffer multiple({&shared, &other});
	FakeFrameBuffer duplicates({&replacement, &replacement});
	auto multipleHandle = graph.importFrameBuffer(textureDesc("Multiple"), &multiple);
	expect(!graph.rebindImportedFrameBuffer(multipleHandle, &duplicates, RenderGraphResourceLayout::ShaderRead),
		"rebind must reject duplicate new texture pointers before mutating resource identities");
	expect(multipleHandle->get<DeviceFrameBuffer>() == &multiple, "duplicate attachment rejection must preserve the framebuffer");
}

void testDepthOnlyRebindAndUpdatedMetadata()
{
	RenderGraph graph;
	FakeTexture oldDepth;
	FakeTexture newDepth;
	FakeFrameBuffer original({}, &oldDepth);
	FakeFrameBuffer replacement({}, &newDepth);
	auto desc = textureDesc("DepthOnly");
	desc.initialDepthLayout = RenderGraphResourceLayout::DepthAttachment;
	auto target = graph.importFrameBuffer(desc, &original);
	expect(graph.rebindImportedFrameBuffer(target, &replacement, RenderGraphResourceLayout::Unknown, RenderGraphResourceLayout::DepthRead),
		"depth-only framebuffer rebind should not require a color state");
	auto depthHandle = graph.depthAttachment(target);
	auto attachmentDesc = graph.resource(depthHandle)->desc;
	expect(attachmentDesc.initialDepthLayout == RenderGraphResourceLayout::DepthRead, "rebind must update attachment initial state metadata");
	auto importedAgain = graph.importTexture(attachmentDesc, &newDepth);
	expect(importedAgain.isValid() && importedAgain.index() == depthHandle.index(), "reimport after rebind must preserve identity without a false metadata conflict");
}

void testBlitFitsBothTextures()
{
	RenderGraph graph;
	FakeTexture source;
	FakeTexture destination;
	auto sourceDesc = textureDesc("WideSource");
	sourceDesc.size = vec2(128.0f, 32.0f);
	auto destinationDesc = textureDesc("TallDestination");
	destinationDesc.size = vec2(64.0f, 96.0f);
	auto sourceHandle = graph.importTexture(sourceDesc, &source);
	auto destinationHandle = graph.importTexture(destinationDesc, &destination);
	auto root = graph.addBlitNode("Blit", sourceHandle, destinationHandle);
	expect(graph.compile(root), "blit between differently sized resources should compile");
	FakeRenderCommand command;
	RenderGraphContext context(&command, nullptr, nullptr);
	expect(graph.execute(context), "blit between differently sized resources should execute");
	expect(command.blits.size() == 1 && command.blits[0].size.x == 64 && command.blits[0].size.y == 32,
		"blit extent must fit within both source and destination");
}

void testImplicitRasterFinalLayouts()
{
	RenderGraph graph;
	FakeTexture color;
	FakeTexture depth;
	FakeFrameBuffer frameBuffer({&color}, &depth);
	auto desc = textureDesc("RasterTarget");
	desc.initialColorLayout = RenderGraphResourceLayout::ColorAttachment;
	auto target = graph.importFrameBuffer(desc, &frameBuffer);
	FakeRenderPass renderPass;
	renderPass.init({{ImageFormat::RGBA8_UNorm, false}, {ImageFormat::D24_UNorm_S8_UInt, true}}, DeviceRenderPass::OpType::LOADCLEAR_AND_STORE, true);
	RenderGraphPassDesc accesses;
	accesses.writeColor(graph.colorAttachment(target), RenderGraphResourceLayout::ShaderRead)
		.writeDepth(graph.depthAttachment(target), RenderGraphResourceLayout::DepthRead);
	FakeRenderCommand command;
	RenderGraphContext context(&command, nullptr, nullptr);
	std::string message;
	expect(RenderGraphTestAccess::finishRasterPass(graph, context, target, &renderPass, accesses.resourceAccesses, message),
		"final state tracking should accept implicit render pass transitions");
	expect(command.barriers.size() == 2, "both color and depth attachment writes need visibility to shader reads");
	for(const auto& barrier : command.barriers)
	{
		auto expectedLayout = barrier.texture == &color ? DeviceTextureLayout::ShaderRead : DeviceTextureLayout::DepthRead;
		expect(barrier.before.layout == expectedLayout && barrier.after.layout == expectedLayout,
			"post-pass barriers must start from the backend's actual final layout");
		expect(barrier.before.usage == (barrier.texture == &color ? DeviceTextureUsage::ColorAttachmentWrite : DeviceTextureUsage::DepthAttachmentWrite),
			"implicit layout tracking must preserve the producer write scope");
	}
}

RenderGraphIndexedDrawData indexedTriangle(RenderGraphResourceHandle texture, bool index32 = false)
{
	RenderGraphIndexedDrawData data;
	data.vertexLayout = {8, {{VertexAttributeFormat::Float2, 0}}};
	data.vertices.resize(4 * 8);
	data.uniformData.resize(64);
	data.indexType = index32 ? RenderGraphIndexType::UInt32 : RenderGraphIndexType::UInt16;
	const uint32_t wideIndices[] = {0, 0, 1, 2};
	const uint16_t shortIndices[] = {0, 0, 1, 2};
	data.indices.resize(index32 ? sizeof(wideIndices) : sizeof(shortIndices));
	std::memcpy(data.indices.data(), index32 ? static_cast<const void*>(wideIndices) : shortIndices, data.indices.size());
	RenderGraphIndexedDraw draw;
	draw.texture = texture;
	draw.indexCount = 3;
	draw.firstIndex = 1;
	draw.vertexOffset = 1;
	draw.scissor = vec4(-5, -10, 100, 100);
	data.draws.push_back(draw);
	return data;
}

void testIndexedDrawValidation()
{
	RenderGraph graph;
	FakeTexture texture;
	auto handle = importTexture(graph, texture, "IndexedTexture");
	for(bool wide : {false, true})
	{
		auto data = indexedTriangle(handle, wide);
		expect(data.validate(), "both index widths must accept base vertex and first index offsets");
		data.draws[0].vertexOffset = 2;
		expect(!data.validate(), "base vertex must not overrun uploaded vertices");
		data.draws[0].vertexOffset = -1;
		expect(!data.validate(), "negative resolved vertex index must fail");
		data = indexedTriangle(handle, wide);
		data.draws[0].indexCount = 4;
		expect(!data.validate(), "out-of-range index count must fail");
		data = indexedTriangle(handle, wide);
		data.indices.pop_back();
		expect(!data.validate(), "partial index element must fail");
	}
	auto data = indexedTriangle(handle);
	data.vertexLayout.attributes[0].offset = 4;
	expect(!data.validate(), "attribute cannot extend past vertex stride");
	data = indexedTriangle(handle);
	data.draws[0].scissor.x = std::numeric_limits<float>::infinity();
	expect(!data.validate(), "non-finite scissor must fail");
	data = indexedTriangle(handle);
	data.uniformData.clear();
	expect(!data.validate(), "indexed draws must have uniform data");
	data = indexedTriangle(handle);
	data.draws.clear();
	data.vertices.clear();
	data.indices.clear();
	expect(data.validate(), "empty ImGui frames are valid");
}

void testMultipleViewQueuesAndCameras()
{
	FakeBackend backend;
	RenderGraph graph;
	FakeTexture shadowDepth, mainColor, mirrorColor;
	FakeFrameBuffer shadowTarget({}, &shadowDepth), mainTarget({&mainColor}), mirrorTarget({&mirrorColor}, nullptr, vec2(32, 16));
	auto shadowDesc = textureDesc("Shadow");
	shadowDesc.role = TextureRoleEnum::AS_DEPTH;
	auto shadow = graph.importFrameBuffer(shadowDesc, &shadowTarget);
	auto main = graph.importFrameBuffer(textureDesc("Main"), &mainTarget);
	auto mirror = graph.importFrameBuffer(textureDesc("Mirror"), &mirrorTarget);
	RenderQueue shadowQueue, mainQueue, mirrorQueue;
	Camera mainCamera, mirrorCamera;
    RenderViewData mainData, mirrorData;
	RenderGraphRasterPassDesc pass;
	pass.name = "Shadow";
	pass.frameBufferResource = shadow;
	pass.attachments = {{ImageFormat::D24_UNorm_S8_UInt, true}};
	pass.opType = DeviceRenderPass::OpType::LOADCLEAR_AND_STORE;
	pass.sceneQueue = &shadowQueue;
	RenderGraphPassDesc accesses;
	accesses.writeDepth(graph.depthAttachment(shadow), RenderGraphResourceLayout::DepthRead);
	pass.resourceAccesses = accesses.resourceAccesses;
	auto shadowNode = graph.addRasterNode(pass, [](RenderGraphPassContext& context) { context.drawSceneQueue(); });
	expect(shadowNode.output().index() == graph.depthAttachment(shadow).index(), "depth-only views should expose depth as default output");
	auto addView = [&](RenderGraphResourceHandle target, Camera* camera, RenderQueue* queue)
	{
		pass.name = "Scene";
		pass.frameBufferResource = target;
		pass.attachments = {{ImageFormat::RGBA8_UNorm, false}};
		pass.sceneQueue = queue;
		pass.camera = camera;
        const RenderViewData* view = camera == &mainCamera ? &mainData : &mirrorData;
        pass.viewData = view;
		accesses.resourceAccesses.clear();
		accesses.readDepth(shadowNode.output()).writeColor(graph.colorAttachment(target), RenderGraphResourceLayout::ShaderRead);
		pass.resourceAccesses = accesses.resourceAccesses;
		return graph.addRasterNode(pass, [camera, queue, view](RenderGraphPassContext& context)
		{
            expect(context.viewData() == view, "each view must bind its own snapshot");
			expect(context.camera() == camera && context.sceneQueue() == queue, "view context must remain local to each pass");
			context.drawSceneQueue();
		}).dependsOn(shadowNode);
	};
	auto mainNode = addView(main, &mainCamera, &mainQueue);
	auto mirrorNode = addView(mirror, &mirrorCamera, &mirrorQueue);
	RenderGraphPassDesc rootDesc;
	rootDesc.name = "CompositeViews";
	rootDesc.readColor(mainNode.output()).readColor(mirrorNode.output());
	auto root = graph.addExternalNode(rootDesc).dependsOn(mainNode).dependsOn(mirrorNode);
	std::string message;
	expect(graph.compile(root, &message), "independent views sharing a shadow producer must compile: " + message);
	FakeRenderCommand command;
	RenderQueue fallbackQueue;
	RenderGraphContext context(&command, nullptr, &fallbackQueue);
	expect(graph.execute(context, &message), "multi-view graph must execute: " + message);
	expect(backend.stages.size() == 3, "different view targets must have distinct stages even with the same pass name");
	expect(backend.stages[0]->lastQueue == &shadowQueue && backend.stages[1]->lastQueue == &mainQueue
		&& backend.stages[2]->lastQueue == &mirrorQueue, "pass queues must override the legacy frame queue");
	expect(backend.stages[1]->observedCamera == &mainCamera && backend.stages[2]->observedCamera == &mirrorCamera,
		"backend uniform updates must receive the correct view camera");
}

void testIndexedOverlayAndPresent()
{
	for(bool wide : {false, true})
	{
		FakeBackend backend;
		RenderGraph graph;
		FakeTexture screenColor, sampledTexture;
		FakeFrameBuffer screen({&screenColor});
		backend.swapchain = {&screen};
		auto target = graph.importSwapChainFrameBuffer(0);
		auto color = graph.colorAttachment(target);
		auto sampled = importTexture(graph, sampledTexture, "OffscreenView");
		expect(graph.importSampledTexture("ImGuiAlias", &sampledTexture).index() == sampled.index(),
			"ImGui imports must reuse the offscreen view resource identity");
		RenderGraphRasterPassDesc pass;
		pass.name = "ScreenComposite";
		pass.frameBufferResource = target;
		pass.attachments = {{ImageFormat::RGBA8_UNorm, false}};
		pass.opType = DeviceRenderPass::OpType::LOADCLEAR_AND_STORE;
		RenderGraphPassDesc accesses;
		accesses.writeColor(color);
		pass.resourceAccesses = accesses.resourceAccesses;
		auto composite = graph.addRasterNode(pass);
		pass.name = "GuiOverlay";
		pass.opType = DeviceRenderPass::OpType::LOAD_AND_STORE;
		accesses.resourceAccesses.clear();
		accesses.readWriteColor(color);
		pass.resourceAccesses = accesses.resourceAccesses;
		auto gui = graph.addRasterNode(pass).dependsOn(composite);
		pass.name = "ImGuiOverlay";
		MaterialInstance material;
		pass.material = &material;
		auto data = indexedTriangle(sampled, wide);
		auto clipped = data.draws[0];
		clipped.scissor = vec4(100, 100, 5, 5);
		data.draws.insert(data.draws.begin(), clipped);
		int callbacks = 0;
		RenderGraphIndexedDraw callback;
		callback.callback = [&callbacks]() { callbacks++; };
		data.draws.insert(data.draws.begin(), callback);
		auto overlay = graph.addIndexedRasterNode(pass, std::move(data)).dependsOn(gui);
		auto present = graph.addPresentNode("Present", color).dependsOn(overlay);
		std::string message;
		expect(graph.compile(present, &message), "screen, GUI, indexed overlay, present chain must compile: " + message);
		FakeRenderCommand command;
		RenderGraphContext context(&command, nullptr, nullptr);
		expect(graph.execute(context, &message), "indexed overlay must execute: " + message);
		auto stage = backend.stages.back();
		expect(callbacks == 1 && stage->drawCount == 1, "callbacks execute once and fully clipped geometry is skipped");
		expect(stage->index32 == wide && stage->lastFirstIndex == 1 && stage->lastVertexOffset == 1,
			"index width and draw offsets must reach the backend unchanged");
		expect(stage->scissor.x == 0 && stage->scissor.y == 0 && stage->scissor.z == 64 && stage->scissor.w == 64,
			"scissor must be clamped to target extent");
		expect(!command.barriers.empty() && command.barriers.back().texture == &screenColor
			&& command.barriers.back().before.layout == DeviceTextureLayout::ColorAttachment
			&& command.barriers.back().after.layout == DeviceTextureLayout::Present,
			"only final graph node transitions the swapchain to presentation");
		expect(RenderGraphTestAccess::colorState(graph, color).layout == DeviceTextureLayout::Present,
			"graph must preserve presentation state for the next frame");
	}
}

void testSwapChainRecreation()
{
    FakeBackend backend;
    RenderGraph graph;
    FakeTexture a, b, c, depth, nextDepth;
    FakeFrameBuffer first({&a}, &depth), second({&b}, &depth);
    FakeFrameBuffer swapped({&b}, &nextDepth, vec2(128, 96)), extra({&c}, &nextDepth, vec2(128, 96));
    std::vector<RenderGraphResourceHandle> targets;
    backend.swapchain = {&first, &second};
    graph.refreshSwapChainFrameBuffers(targets);
    auto color = graph.colorAttachment(targets[0]);
    auto sharedDepth = graph.depthAttachment(targets[1]);
    backend.swapchain = {&swapped};
    graph.refreshSwapChainFrameBuffers(targets);
    expect(color->texture == &b && sharedDepth->texture == &nextDepth && color->desc.size.x == 128,
        "swapchain shrink must rebind color and shared depth, including reused texture addresses");
    expect(targets[1]->frameBuffer == nullptr, "retired image must release its old framebuffer");
    backend.swapchain.push_back(&extra);
    graph.refreshSwapChainFrameBuffers(targets);
    expect(targets.size() == 2 && graph.colorAttachment(targets[1])->texture == &c && graph.validate(),
        "swapchain growth must reuse the retired slot without stale texture aliases");
}

void testPresentRejectsOffscreenTexture()
{
	RenderGraph graph;
	FakeTexture texture;
	auto resource = importTexture(graph, texture, "Offscreen");
	auto present = graph.addPresentNode("InvalidPresent", resource);
	std::string message;
	expect(!graph.compile(present, &message) && message.find("not a swapchain") != std::string::npos,
		"Present must reject textures outside the swapchain");
}

}
}

int main(int argc, char** argv)
{
	using namespace tzw;
	Engine::shared()->setRenderBackEnd(nullptr);
    if (argc == 3 && std::string(argv[1]) == "--hiz")
    {
        Tfile::shared()->addSearchPath(std::string(argv[2]) + "/");
        testHiZ();
        return failureCount == 0 ? 0 : 1;
    }
    if(argc == 2 && std::string(argv[1]) == "--model-materials")
    {
        testSharedModelMaterials();
        return failureCount == 0 ? 0 : 1;
    }
    testFoliageClusters();
    testFoliageCollection();
    testDeviceCommandList();
    testVulkanStageRecording();
    testRenderThread();
    testFrameResourceRetirement();
    testItemBufferRange();
	testTypedResourceHandles();
	testOwnedEmptyTexture();
	testNeutralStageAndUniformUpload();
	testBasicImageFormats();
	testDependencyCycle();
	testInvalidResourceHandle();
	testGraphOwnedReadBeforeWrite();
	testMissingRawDependency();
	testMissingWarDependency();
	testMissingWawDependency();
	testLegalExplicitDependencyChain();
	testExecuteRequiresSuccessfulCompile();
	testAttachmentIdentityAndConflict();
	testImportedFrameBufferRebind();
	testRejectedBarrierDoesNotAdvanceState();
	testSameLayoutWriteBarrier();
	testConflictingAccessDeclarations();
	testUnknownStateAndIncompatibleBeforeLayout();
	testExplicitReadFinalLayout();
	testWriteWithoutExplicitFinalLayout();
	testRebindRejectsSharedAndDuplicateAttachments();
	testDepthOnlyRebindAndUpdatedMetadata();
	testImplicitRasterFinalLayouts();
	testBlitFitsBothTextures();
	testIndexedDrawValidation();
	testMultipleViewQueuesAndCameras();
	testIndexedOverlayAndPresent();
    testSwapChainRecreation();
	testPresentRejectsOffscreenTexture();
	if(failureCount != 0)
	{
		std::cerr << failureCount << " RenderGraph test(s) failed.\n";
		return 1;
	}
	std::cout << "All RenderGraph tests passed.\n";
	return 0;
}
