#include "GraphicsRenderer.h"

#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <utility>

#include "2D/IMGUISystem.h"
#include "BackEnd/RenderBackEndBase.h"
#include "Utility/log/Log.h"
#include "CSMShadowSystem.h"
#include "Engine/Engine.h"
#include "GameViewport.h"
#include "RenderQueues.h"
#include "Scene/Scene.h"
#include "Scene/SceneMgr.h"
#include "3D/Vegetation/FoliageSystem.h"
#include "Engine/DebugSystem.h"
#include "SceneView.h"
#include "Technique/MaterialInstance.h"

namespace tzw
{
	GraphicsRenderer::GraphicsRenderer()
	{
        m_sceneView = nullptr;
        m_csmShadowSystem = nullptr;
	}

    void GraphicsRenderer::init()
    {
        auto backEnd = Engine::shared()->getRenderBackEnd();

        m_sceneView = new SceneView(m_renderGraph);
        m_sceneView->init();
        m_mainViewSize = Engine::shared()->winSize();
        m_sceneView->setRenderSettings(&m_renderSettings);
        m_csmShadowSystem = new CSMShadowSystem();
        m_csmShadowSystem->init(m_renderGraph);

        m_renderGraph.refreshSwapChainFrameBuffers(m_screenFrameBuffers);
        m_textureToScreenMat = new MaterialInstance();
        m_textureToScreenMat->loadFromMaterial("TextureToScreen");
        backEnd->setFrameWait([this] { m_renderThread.flush(); });
        m_initialized = true;
        std::atexit([] { GraphicsRenderer::shared()->shutdown(); });
    }

    void GraphicsRenderer::shutdown()
    {
        if (!m_initialized) return;
        m_renderThread.shutdown();
        for (auto& frame : m_frames) frame.drawables.clear();
        m_renderScene.clear();
        auto* backend = Engine::shared()->getRenderBackEnd();
        backend->setFrameWait({});
        backend->waitForRenderIdle();
        backend->releaseRetiredResources();
        m_initialized = false;
    }

    RenderSettings& GraphicsRenderer::renderSettings()
    {
        return m_renderSettings;
    }

    const RenderSettings& GraphicsRenderer::renderSettings() const
    {
        return m_renderSettings;
    }

    void GraphicsRenderer::initImguiStuff()
    {
        m_imguiMat = new MaterialInstance();
        m_imguiMat->loadFromMaterial("IMGUI");
        ImGuiIO& io = ImGui::GetIO();
        unsigned char* pixels;
        int width, height;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
        RenderGraphResourceDesc desc;
        desc.name = "ImGui.Font";
        desc.format = ImageFormat::RGBA8_UNorm;
        desc.usage = TextureUsageEnum::SAMPLE_ONLY;
        desc.size = vec2(width, height);
        m_imguiFont = m_renderGraph.createTexture(desc, pixels);
        io.Fonts->TexID = m_imguiFont->get<DeviceTexture>();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
    }
    SceneView* GraphicsRenderer::createSceneView(Camera* camera, vec2 size)
    {
        if(!camera || size.x <= 0 || size.y <= 0) return nullptr;
        m_renderThread.flush();
        auto view = new SceneView(m_renderGraph, camera, static_cast<int>(m_additionalSceneViews.size()) + 1, size);
        view->init();
        view->setRenderSettings(&m_renderSettings);
        m_additionalSceneViews.emplace_back(view);
        return view;
    }

    void GraphicsRenderer::resizeMainView(vec2 size)
    {
        m_sceneView->resize(size);
        if (m_gameFrameBuffer.isValid()) m_renderGraph.resizeOwnedFrameBuffer(m_gameFrameBuffer, size);
        if (auto scene = g_GetCurrScene())
            if (auto camera = scene->defaultGUICamera()) camera->setOrtho(0, size.x, 0, size.y, -1, 100);
        m_mainViewSize = size;
    }

    void GraphicsRenderer::preTick()
    {
        if(m_sceneView)
        {
            auto engine = Engine::shared();
            const auto size = engine->winSize();
            if (engine->gameViewport() && (size.x != m_mainViewSize.x || size.y != m_mainViewSize.y))
            {
                // Previous submissions may still reference attachments about to be replaced.
                engine->getRenderBackEnd()->waitForRenderIdle();
                resizeMainView(size);
            }
            if (auto* scene = g_GetCurrScene())
                if (auto* camera = scene->defaultCamera()) camera->setViewportSize(size.x, size.y);
        }
    }
	void GraphicsRenderer::render()
	{
        auto backEnd = Engine::shared()->getRenderBackEnd();
        auto& frame = m_frames[m_frameIndex];
        if (auto* scene = g_GetCurrScene())
        {
            scene->syncProxies(frame.drawables);
            FoliageSystem::shared()->syncRenderProxy(frame.drawables);
        }
        else
        {
            frame.drawables.clear();
        }

        // Keep the previous view and material snapshots alive through playback.
        m_renderThread.flush();
        // N has finished playback and its GPU fence. This also drains skipped frames.
        backEnd->releaseRetiredResources();
        // Debug lines rewrite their vertex buffers, so upload them after the fence.
        if (g_GetCurrScene()) DebugSystem::shared()->syncProxies(frame.drawables);
        frame.drawables.syncResources();
        auto status = backEnd->prepareFrame();
        if (status == FrameStatus::SwapChainRecreated)
        {
            m_renderGraph.refreshSwapChainFrameBuffers(m_screenFrameBuffers);
            auto engine = Engine::shared();
            if (!engine->gameViewport()) resizeMainView(engine->winSize());
            if (m_displayFrameBuffer.isValid())
                m_renderGraph.resizeOwnedFrameBuffer(m_displayFrameBuffer, engine->framebufferSize());
        }
        if (status != FrameStatus::Ready)
        {
            m_sceneView->resetOcclusionHistory();
            for (auto* view : m_additionalSceneViews) view->resetOcclusionHistory();
            IMGUISystem::shared()->discardFrame();
            return;
        }
        collectFrame(frame);
        m_frameIndex = 1 - m_frameIndex;
        m_renderThread.submit(
            [this, &frame] { buildCommandList(frame, m_commandList); },
            [this, backEnd]
            {
                if (!backEnd->executeCommandList(m_commandList))
                    throw std::runtime_error("Failed to execute the frame device command list");
            }, frame.settings.renderThreadEnabled());
    }

    size_t GraphicsRenderer::lastFrameDrawCallCount(const char* passName)
    {
        m_renderThread.flush();
        return m_commandList.drawCallCount(passName);
    }

    void GraphicsRenderer::collectFrame(RenderFrame& frame)
    {
        auto* engine = Engine::shared();
        frame.settings = m_renderSettings;
        frame.framebufferSize = engine->framebufferSize();
        frame.imageIndex = engine->getRenderBackEnd()->getCurrSwapIndex();
        Scene* scene = g_GetCurrScene();
        frame.guiView.passes = DrawPassType::Unset;
        if (auto* camera = scene ? scene->defaultGUICamera() : nullptr)
        {
            frame.guiView.passes = DrawPassType::GUI;
            frame.guiView.view = camera->getViewMatrix();
            frame.guiView.projection = camera->projection();
            frame.guiSize = engine->winSize();
        }
        m_sceneView->preTick(frame.settings);
        for (auto* view : m_additionalSceneViews) view->preTick(frame.settings);
        for (auto* view : m_additionalSceneViews) view->collect();
        m_sceneView->collect();
        if (frame.settings.shadowsEnabled())
        {
            m_csmShadowSystem->collect();
            m_sceneView->collectShadowMatrices();
            for (auto* view : m_additionalSceneViews) view->collectShadowMatrices();
        }
        if (frame.settings.aaEnabled())
        {
            if (auto* camera = m_sceneView->camera()) camera->setOffsetPixel(0, 0);
            for (auto* view : m_additionalSceneViews)
                if (auto* camera = view->camera()) camera->setOffsetPixel(0, 0);
        }

        auto* viewport = engine->gameViewport();
        frame.hosted = viewport != nullptr;
        const bool gameImGui = engine->delegate()->usesGameImGui();
        if ((viewport || gameImGui) && !m_imguiMat) initImguiStuff();
        frame.gameUI = {};
        frame.hostUI = {};
        if (gameImGui)
        {
            IMGUISystem::shared()->renderIMGUI();
            collectImgui(IMGUISystem::shared()->getDrawData(), frame.gameUI);
        }
        if (viewport)
        {
            if (!m_gameFrameBuffer.isValid())
            {
                RenderGraphResourceDesc desc;
                desc.name = "Game Viewport";
                desc.format = ImageFormat::RGBA8_UNorm;
                desc.size = engine->winSize();
                m_gameFrameBuffer = m_renderGraph.createFrameBuffer(desc,
                    {{ImageFormat::RGBA8_UNorm, false}, {ImageFormat::D24_UNorm_S8_UInt, true}},
                    DeviceRenderPass::OpType::LOADCLEAR_AND_STORE, false);
            }
            auto* gameFrame = m_renderGraph.colorAttachment(m_gameFrameBuffer)->get<DeviceTexture>();
            gameFrame->useOpaqueSampledView();
            collectImgui(viewport->drawHost(g_GetCurrScene(), gameFrame), frame.hostUI);
        }
    }

    void GraphicsRenderer::buildCommandList(RenderFrame& frame, DeviceCommandList& list)
    {
        list.startRecord();
        m_renderScene.applyUpdates(frame.drawables);
        m_renderScene.collectUICommands(frame.guiView, frame.guiSize, m_guiQueue);
        m_sceneView->setRenderSettings(&frame.settings);
        for (auto* view : m_additionalSceneViews) view->setRenderSettings(&frame.settings);
        for (auto* view : m_additionalSceneViews) view->collectProxies(m_renderScene);
        m_sceneView->collectProxies(m_renderScene);
        m_renderGraph.beginBuild();
        std::vector<RenderGraphNode> shadows;
        if (frame.settings.shadowsEnabled()) shadows = m_csmShadowSystem->buildRenderGraph(m_renderScene);
        std::vector<RenderGraphNode> viewOutputs;
        for(auto view : m_additionalSceneViews)
        {
            view->setShadowNodes(shadows);
            viewOutputs.emplace_back(view->buildRenderGraph());
        }
        m_sceneView->setShadowNodes(shadows);
        auto sceneOutput = m_sceneView->buildRenderGraph();
        for(auto output : viewOutputs) sceneOutput.dependsOn(output);
        auto present = buildScreenGraph(sceneOutput, frame);
        std::string message;
        RenderGraphContext graphContext(&list, nullptr, nullptr);
        if(m_renderGraph.compile(present, &message) && m_renderGraph.execute(graphContext, &message))
        {
            m_sceneView->onGraphExecuted();
            for(auto view : m_additionalSceneViews) view->onGraphExecuted();
        }
        else
        {
            tlogError("Frame RenderGraph failed:\n%s", message.c_str());
            throw std::runtime_error("Cannot submit an incomplete frame: " + message);
        }
        list.endRecord();
    }

    RenderGraphNode GraphicsRenderer::buildScreenGraph(RenderGraphNode sceneOutput, RenderFrame& frame)
    {
        auto swapTarget = m_screenFrameBuffers.at(frame.imageIndex);
        bool srgb = Engine::shared()->getRenderBackEnd()->isSwapChainSRGB();
        DeviceAttachmentInfoList attachments = {
            {srgb ? ImageFormat::RGBA8_UNorm : ImageFormat::Surface, false}, {ImageFormat::D24_UNorm_S8_UInt, true}
        };
        if (srgb && !m_displayFrameBuffer.isValid())
        {
            // Compose the tone-mapped scene and the UI in their shared display encoding.
            RenderGraphResourceDesc desc;
            desc.name = "SDR Display Composite";
            desc.format = ImageFormat::RGBA8_UNorm;
            desc.size = frame.framebufferSize;
            m_displayFrameBuffer = m_renderGraph.createFrameBuffer(desc, attachments,
                DeviceRenderPass::OpType::LOADCLEAR_AND_STORE, false);
            m_presentSRGBMat = MaterialInstance::createFromMaterial("PresentSRGB");
        }
        auto displayTarget = srgb ? m_displayFrameBuffer : swapTarget;
        const auto displayAttachments = attachments;
        auto target = displayTarget;
        if (frame.hosted)
        {
            attachments.front().format = ImageFormat::RGBA8_UNorm;
            target = m_gameFrameBuffer;
        }
        auto color = m_renderGraph.colorAttachment(target);
        auto depth = m_renderGraph.depthAttachment(target);
        RenderGraphRasterPassDesc screen;
        screen.name = "Texture To Screen";
        screen.frameBufferResource = target;
        screen.attachments = attachments;
        screen.opType = DeviceRenderPass::OpType::LOADCLEAR_AND_STORE;
        screen.material = m_textureToScreenMat;
        RenderGraphPassDesc accesses;
        accesses.readColor(sceneOutput.output()).writeColor(color).writeDepth(depth);
        screen.resourceAccesses = accesses.resourceAccesses;
        auto composite = m_renderGraph.addFullscreenNode(screen, [sceneOutput](RenderGraphPassContext& context)
        {
            context.bindTexture(1, sceneOutput.output());
            context.bindSinglePipelineDescriptor();
            context.drawScreenQuad();
        }).dependsOn(sceneOutput);

        RenderGraphRasterPassDesc gui;
        gui.name = "GUI";
        gui.frameBufferResource = target;
        gui.attachments = screen.attachments;
        gui.opType = DeviceRenderPass::OpType::LOAD_AND_STORE;
        gui.drawPassMask = DrawPassType::GUI;
        gui.consumesSceneQueue = true;
        gui.sceneQueue = &m_guiQueue;
        accesses.resourceAccesses.clear();
        accesses.readWriteColor(color).readWriteDepth(depth);
        gui.resourceAccesses = accesses.resourceAccesses;
        auto guiNode = m_renderGraph.addRasterNode(gui, [](RenderGraphPassContext& context)
        {
            context.drawSceneQueue();
        }).dependsOn(composite);
        auto finalNode = buildImguiGraph(target, guiNode, attachments, frame.gameUI, false);
        if (frame.hosted)
        {
            finalNode = buildImguiGraph(displayTarget, finalNode, displayAttachments, frame.hostUI, true);
            color = m_renderGraph.colorAttachment(displayTarget);
        }
        if (srgb)
        {
            auto displayColor = color;
            color = m_renderGraph.colorAttachment(swapTarget);
            RenderGraphRasterPassDesc present;
            present.name = "SDR To sRGB Surface";
            present.frameBufferResource = swapTarget;
            present.attachments = {{ImageFormat::Surface, false}, {ImageFormat::D24_UNorm_S8_UInt, true}};
            present.opType = DeviceRenderPass::OpType::LOADCLEAR_AND_STORE;
            present.material = m_presentSRGBMat;
            RenderGraphPassDesc presentAccess;
            presentAccess.readColor(displayColor).writeColor(color)
                .writeDepth(m_renderGraph.depthAttachment(swapTarget));
            present.resourceAccesses = presentAccess.resourceAccesses;
            finalNode = m_renderGraph.addFullscreenNode(present, [displayColor](RenderGraphPassContext& context)
            {
                context.bindTexture(1, displayColor);
                context.bindSinglePipelineDescriptor();
                context.drawScreenQuad();
            }).dependsOn(finalNode);
        }
        return m_renderGraph.addPresentNode("Present", color).dependsOn(finalNode);
    }

    void GraphicsRenderer::collectImgui(const ImDrawData* drawData, RenderGraphIndexedDrawData& data)
    {
        if (!drawData || drawData->DisplaySize.x <= 0 || drawData->DisplaySize.y <= 0
            || drawData->FramebufferScale.x <= 0 || drawData->FramebufferScale.y <= 0) return;
        data.vertexLayout.stride = sizeof(ImDrawVert);
        data.vertexLayout.attributes = {
            {VertexAttributeFormat::Float2, IM_OFFSETOF(ImDrawVert, pos)},
            {VertexAttributeFormat::Float2, IM_OFFSETOF(ImDrawVert, uv)},
            {VertexAttributeFormat::UNorm8x4, IM_OFFSETOF(ImDrawVert, col)}
        };
        static_assert(sizeof(ImDrawIdx) == 2 || sizeof(ImDrawIdx) == 4, "Unsupported ImGui index size");
        data.indexType = sizeof(ImDrawIdx) == 4 ? RenderGraphIndexType::UInt32 : RenderGraphIndexType::UInt16;
        Matrix44 projection;
        projection.ortho(drawData->DisplayPos.x, drawData->DisplayPos.x + drawData->DisplaySize.x,
            drawData->DisplayPos.y + drawData->DisplaySize.y, drawData->DisplayPos.y, 0.1f, 10.0f);
        data.uniformData.resize(sizeof(projection));
        std::memcpy(data.uniformData.data(), &projection, sizeof(projection));
        uint32_t indexOffset = 0;
        int32_t vertexOffset = 0;
        for(int listIndex = 0; listIndex < drawData->CmdListsCount; ++listIndex)
        {
            const auto list = drawData->CmdLists[listIndex];
            if(list->VtxBuffer.Size > 0)
            {
                const auto bytes = reinterpret_cast<const uint8_t*>(list->VtxBuffer.Data);
                data.vertices.insert(data.vertices.end(), bytes, bytes + list->VtxBuffer.Size * sizeof(ImDrawVert));
            }
            if(list->IdxBuffer.Size > 0)
            {
                const auto bytes = reinterpret_cast<const uint8_t*>(list->IdxBuffer.Data);
                data.indices.insert(data.indices.end(), bytes, bytes + list->IdxBuffer.Size * sizeof(ImDrawIdx));
            }
            for(int commandIndex = 0; commandIndex < list->CmdBuffer.Size; ++commandIndex)
            {
                const auto command = &list->CmdBuffer[commandIndex];
                RenderGraphIndexedDraw draw;
                if(command->UserCallback)
                {
                    // Each indexed draw restores the graph pipeline, descriptors, buffers and scissor.
                    if(command->UserCallback != ImDrawCallback_ResetRenderState)
                    {
                        // User callbacks borrow live ImGui lists and the current UI context.
                        command->UserCallback(list, command);
                    }
                    continue;
                }
                if(command->ElemCount == 0) continue;
                draw.texture = command->TextureId
                    ? m_renderGraph.importSampledTexture("ImGui.Texture", static_cast<DeviceTexture*>(command->TextureId))
                    : m_imguiFont;
                draw.indexCount = command->ElemCount;
                draw.firstIndex = indexOffset + command->IdxOffset;
                draw.vertexOffset = vertexOffset + command->VtxOffset;
                const auto origin = drawData->DisplayPos;
                const auto scale = drawData->FramebufferScale;
                draw.scissor = vec4((command->ClipRect.x - origin.x) * scale.x,
                    (command->ClipRect.y - origin.y) * scale.y,
                    (command->ClipRect.z - command->ClipRect.x) * scale.x,
                    (command->ClipRect.w - command->ClipRect.y) * scale.y);
                data.draws.emplace_back(std::move(draw));
            }
            indexOffset += list->IdxBuffer.Size;
            vertexOffset += list->VtxBuffer.Size;
        }
    }

    RenderGraphNode GraphicsRenderer::buildImguiGraph(RenderGraphResourceHandle target, RenderGraphNode previous,
        const DeviceAttachmentInfoList& attachments, RenderGraphIndexedDrawData& data, bool clearTarget)
    {
        if (data.uniformData.empty()) return previous;
        RenderGraphRasterPassDesc pass;
        pass.name = clearTarget ? "Viewport Host ImGui" : "ImGui";
        pass.frameBufferResource = target;
        pass.attachments = attachments;
        pass.opType = clearTarget ? DeviceRenderPass::OpType::LOADCLEAR_AND_STORE : DeviceRenderPass::OpType::LOAD_AND_STORE;
        pass.material = m_imguiMat;
        RenderGraphPassDesc accesses;
        auto color = m_renderGraph.colorAttachment(target);
        auto depth = m_renderGraph.depthAttachment(target);
        if (clearTarget) accesses.writeColor(color).writeDepth(depth);
        else accesses.readWriteColor(color).readWriteDepth(depth);
        pass.resourceAccesses = accesses.resourceAccesses;
        return m_renderGraph.addIndexedRasterNode(pass, std::move(data)).dependsOn(previous);
    }

}
