#pragma once
#include "Base/Singleton.h"
#include <string>

namespace tzw
{
class LoadingUI : public Singleton<LoadingUI>
{
public:
    void show() { m_visible = true; }
    void hide() { m_visible = false; }
    bool isVisible() const { return m_visible; }
    std::string getTipsInfo() const { return m_tips; }
    void setTipsInfo(const std::string& tips) { m_tips = tips; }
private:
    bool m_visible = false;
    std::string m_tips = "Loading...";
};
}
