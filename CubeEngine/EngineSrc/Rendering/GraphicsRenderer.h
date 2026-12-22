#pragma once
#include "../Engine/EngineDef.h"
#include "3D/Thumbnail.h"
#include "BackEnd/DeviceRenderStage.h"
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
        void shutdown();
		void updateThumbNail(ThumbNail * thumb);
		std::vector<ThumbNail *> & getThumbNailList();
		RenderSettings& renderSettings();
		const RenderSettings& renderSettings() const;
		void preTick();
		SceneView* createSceneView(Camera* camera, vec2 size);
	private:
        // View queues and their snapshots are leased to buildCommandList until
        // it returns. Only the device list survives into concurrent playback.
        struct RenderFrame
        {
            RenderSettings settings;
            DrawableFrame drawables;
            int imageIndex = 0;
            bool hosted = false;
            RenderGraphIndexedDrawData gameUI;
            RenderGraphIndexedDrawData hostUI;
            DeviceFrameBuffer* thumbnail = nullptr;
        };
        void collectFrame(RenderFrame& frame);
        void buildCommandList(RenderFrame& frame, DeviceCommandList& list);
        void collectImgui(const ImDrawData* drawData, RenderGraphIndexedDrawData& data);
        RenderScene m_renderScene;
        RenderFrame m_frame;
        DeviceCommandList m_commandList;
        RenderThread m_renderThread;
        bool m_initialized = false;
		RenderGraph m_renderGraph;
		RenderSettings m_renderSettings;
		SceneView * m_sceneView;
		std::vector<SceneView*> m_additionalSceneViews;
		CSMShadowSystem * m_csmShadowSystem;
		DeviceRenderStage * m_thumbNailRenderStage;
		RenderQueue * m_guiQueue;
		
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
		std::vector<ThumbNail *> m_thumbNailList;
		RenderGraphNode buildScreenGraph(RenderGraphNode sceneOutput, RenderFrame& frame);
        RenderGraphNode buildImguiGraph(RenderGraphResourceHandle target, RenderGraphNode previous,
            const DeviceAttachmentInfoList& attachments, RenderGraphIndexedDrawData& data, bool clearTarget);
        DeviceFrameBuffer* collectThumbnail();
		void handleThumbNails();
		void collectUICommands();
	};


}
