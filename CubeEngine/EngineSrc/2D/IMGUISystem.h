#pragma once
#include "Event/Event.h"
#include "../Engine/EngineDef.h"
#include "Shader/ShaderProgram.h"
#include "imgui.h"
#include "Base/TranslationMgr.h"
class EventListener;
class ImFont;
namespace tzw
{
	class IMGUIObject
	{
	public:
		virtual ~IMGUIObject() = default;

		virtual void drawIMGUI()
		{
		}
		virtual void drawIMGUI(bool * isOpen)
		{
		}
	};

	class IMGUISystem: public EventListener, public Singleton<IMGUISystem>
	{
	public:
		void NewFrame();
        void discardFrame();
		IMGUISystem();
		void renderData();
		void initGUI(bool captureGameInput = true);
		bool onKeyPress(int keyCode) override;
		bool onKeyRelease(int keyCode) override;
		bool ImGui_ImplGlfwGL2_CreateDeviceObjects();
		bool onMouseRelease(int button, vec2 pos) override;
		bool onMousePress(int button, vec2 pos) override;
		bool onMouseMove(vec2 pos) override;
		void addObject(IMGUIObject * obj);
		bool onCharInput(unsigned int theChar) override;
		bool onScroll(vec2 offset) override;
		void feedKeyPress(int keyCode);
		void feedKeyRelease(int keyCode);
		void feedCharInput(unsigned int theChar);
		void feedMousePress(int button);
		void feedScroll(vec2 offset);
		void renderIMGUI();

		bool isUiCapturingInput();
		void imguiUseSmallFont();
		void imguiUseNormalFont();
		void imguiUseLargeFont();
		void imgui_drawFrame(ImVec2 min, ImVec2 max, float size, ImVec4 color);
		ImDrawData * getDrawData();
	protected:
		std::vector<IMGUIObject *> m_objList;
		bool m_isInit = false;
		bool m_frameStarted = false;
		unsigned int tick = 0;
		ImFont * m_fontNormal;
		ImFont * m_fontLarge;
		ImFont * m_fontSmall;
	};
}
