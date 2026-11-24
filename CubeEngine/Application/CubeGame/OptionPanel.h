#pragma once
#include "2D/IMGUISystem.h"
#include <functional>
#include "Engine/EngineDef.h"

namespace tzw
{
	class OptionPanel : public IMGUIObject
	{
	public:
		// 通过 IMGUIObject 继承
		void drawIMGUI(bool * isOpen) override;
		OptionPanel();
		void open();
    private:
		bool m_loadOpen;
		bool m_saveOpen;
		int m_screenSizeItemCurrent;
		int m_langItemCurrent = 0;
		int m_screenSizeEngineCurrent;
		WindowMode m_windowMode;
		bool m_isOpenSSGI;
		bool m_isOpenSSR;
		bool m_isOpenBloom;
		bool m_isOpenAA;
		bool m_isOpenFog;
		bool m_isOpenShadow;
	};

}
