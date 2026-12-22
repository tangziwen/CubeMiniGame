#pragma once
#include "../Engine/EngineDef.h"
#include "RenderQueues.h"
#include "RenderSettings.h"
#include "BackEnd/DeviceCommandList.h"
#include "RenderThread.h"
#include "RenderScene.h"
#include "RenderGraph.h"
struct ImDrawData;
namespace tzw
{
	class Camera;
	class CSMShadowSystem;
	class DeviceRenderCommand;
	class MaterialInstance;
	class RenderQueue;
	class DeviceTexture;
	class SceneView;
	class GraphicsRenderer:public Singleton<GraphicsRenderer>
	{
	public:
		GraphicsRenderer();
		void init();
		void render();
        // For offline measurements. Waits for the last submission before inspecting it.
        size_t lastFrameDrawCallCount(const char* passName = nullptr);
        void shutdown();
		RenderSettings& renderSettings();
		const RenderSettings& renderSettings() const;
		void preTick();
		SceneView* createSceneView(Camera* camera, vec2 size);
	private:
        // Logic can fill the next drawable list while the worker builds and
        // plays the previous frame. Views and the swapchain are reused after flush.
        struct RenderFrame
        {
            RenderSettings settings;
            DrawableFrame drawables;
            DrawableView guiView;
            vec2 guiSize;
            vec2 framebufferSize;
            int imageIndex = 0;
            bool hosted = false;
            RenderGraphIndexedDrawData gameUI;
            RenderGraphIndexedDrawData hostUI;
        };
        void collectFrame(RenderFrame& frame);
        void buildCommandList(RenderFrame& frame, DeviceCommandList& list);
        void collectImgui(const ImDrawData* drawData, RenderGraphIndexedDrawData& data);
        RenderScene m_renderScene;
        RenderFrame m_frames[2];
        int m_frameIndex = 0;
        DeviceCommandList m_commandList;
        RenderThread m_renderThread;
        bool m_initialized = false;
		RenderGraph m_renderGraph;
		RenderSettings m_renderSettings;
		SceneView * m_sceneView;
		std::vector<SceneView*> m_additionalSceneViews;
		CSMShadowSystem * m_csmShadowSystem;
		RenderQueue m_guiQueue;
		
		void initImguiStuff();
		MaterialInstance * m_imguiMat = nullptr;
		MaterialInstance* m_textureToScreenMat = nullptr;
		MaterialInstance* m_presentSRGBMat = nullptr;
		RenderGraphResourceHandle m_displayFrameBuffer;
        RenderGraphResourceHandle m_gameFrameBuffer;
        vec2 m_mainViewSize;
        void resizeMainView(vec2 size);
		RenderGraphResourceHandle m_imguiFont;
		std::vector<RenderGraphResourceHandle> m_screenFrameBuffers;
		RenderGraphNode buildScreenGraph(RenderGraphNode sceneOutput, RenderFrame& frame);
        RenderGraphNode buildImguiGraph(RenderGraphResourceHandle target, RenderGraphNode previous,
            const DeviceAttachmentInfoList& attachments, RenderGraphIndexedDrawData& data, bool clearTarget);
	};


}
