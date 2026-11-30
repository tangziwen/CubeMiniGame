#include "KeyMapper.h"

#include "Utility/log/Log.h"
#include "Engine/Engine.h"
#define NOMINMAX
#include "dirent.h"
#include "Base/TranslationMgr.h"
#include "Event/EventMgr.h"
namespace tzw
{
	KeyMapper::KeyMapper():m_isOpen(false), m_changeCB(nullptr)
	{
		setIsSwallow(true);
		setStandaloneEventPriority(9999);
		EventMgr::shared()->addStandaloneEventListener(this);
	}

	void KeyMapper::open(std::function<void(int)> keyChangeCallBack)
	{
		m_changeCB = keyChangeCallBack;
		m_isOpen = true;
	}

	bool KeyMapper::isOpen()
	{
		return m_isOpen;
	}

	void KeyMapper::hide()
	{
		m_isOpen = false;
		m_changeCB = nullptr;
	}

	bool KeyMapper::onKeyRelease(int keyCode)
	{
		if(m_isOpen)
		{
			switch(keyCode)
			{
			case TZW_KEY_ESCAPE:
				hide();
				return true;
				break;
			default:
				if(m_changeCB)
				{
					m_changeCB(keyCode);
					hide();
					return true;
				}
				break;
			
			}
		}

		return false;
	}

}
