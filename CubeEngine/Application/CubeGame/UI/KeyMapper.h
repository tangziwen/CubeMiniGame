#pragma once
#include "Engine/EngineDef.h"
#include "Event/Event.h"
#include <functional>

namespace tzw
{
	class KeyMapper : public Singleton<KeyMapper>, EventListener
	{
	public:

		KeyMapper();
		void open(std::function<void(int)> keyChangeCallBack);
		bool isOpen();
		void hide();
		bool onKeyPress(int) override { return m_isOpen; }
		bool onKeyRelease(int keyCode) override;
    private:
		std::function<void(int)> m_changeCB {};
		bool m_isOpen = false;
	};

}
