#ifndef TZW_ENGINEINFO_H
#define TZW_ENGINEINFO_H

#include "AppEntry.h"
#include <string>
#include "EngineSrc/Math/vec2.h"
#include "../BackEnd/WindowBackEndMgr.h"

namespace tzw {
class RenderBackEndBase;
class GameViewport;
class Engine
{
public:
    static Engine *shared();
    float windowWidth() const;
    void setWindowSize(float w, float h);
    static int run(int argc, char *argv[],AppEntry * delegate);
	static void preSetting();
    float windowHeight() const;
    AppEntry *delegate() const;
    void setDelegate(AppEntry *delegate);
    void initSingletons();
    // Logical game extent, shared by gameplay, camera projection and game UI.
    vec2 winSize() const;
    std::string clipboardText() const { return m_winBackEnd->clipboardText(); }
    void setClipboardText(const std::string& text) { m_winBackEnd->setClipboardText(text); }
    vec2 framebufferSize() const { return vec2(m_windowWidth, m_windowHeight); }
	vec2 getMousePos();
    vec2 windowMousePos() const;
    int windowMouseButton(int button) const;
    void setGameViewport(GameViewport* viewport);
    GameViewport* gameViewport() const { return m_gameViewport; }
    bool isUnlimitedCursorRequested() const { return m_unlimitedCursor; }
    void refreshCursorMode();
    float deltaTime() const;
    void update(float delta);
    void onStart();
    float FPS();
    int getDrawCallCount();
    void setDrawCallCount(int drawCallCount);
    void resetDrawCallCount();
    void increaseVerticesIndicesCount(int v,int i);
    void resetVerticesIndicesCount();
    std::string getFilePath(std::string path);
    int getApplyRenderTime() const;
    int getLogicUpdateTime() const;
    int getIndicesCount() const;
    int getVerticesCount() const;
    bool getIsEnableOutLine() const;
    void setIsEnableOutLine(bool isEnableOutLine);
	void setClearColor(float r, float g, float b);
	void setUnlimitedCursor(bool enable);
	std::string getWorkingDirectory();
	int getMouseButton(int mouseButton);
	void loadConfig();
	void saveConfig();
	void changeScreenSetting(int w, int h, WindowMode mode);
    void changeScreenSetting(int w, int h, bool fullscreen);
    WindowMode windowMode() const { return m_windowMode; }
    vec2 configuredWindowSize() const { return m_configuredSize; }
    void onFramebufferResize(int width, int height);
    RenderBackEndBase * getRenderBackEnd();
    void setRenderBackEnd(RenderBackEndBase * backend);
	bool isIsFullScreen() const;
	void setIsFullScreen(const bool isFullScreen);
    void setRenderDeviceType(RenderDeviceType newType);
    RenderDeviceType getRenderDeviceType();
private:
    RenderDeviceType m_type;
	WindowBackEnd * m_winBackEnd{};
    static Engine * m_instance;
    int m_drawCallCount{};
    int m_verticesCount{};
    int m_indicesCount{};
    int m_logicUpdateTime{};
    int m_applyRenderTime{};
    Engine();
    float m_deltaTime{};
    float m_windowWidth{};
    float m_windowHeight{};
	WindowMode m_windowMode = WindowMode::Windowed;
    vec2 m_configuredSize;
    RenderBackEndBase * m_renderBackEnd;
    bool m_isEnableOutLine;
    AppEntry * m_delegate{};
    GameViewport* m_gameViewport = nullptr;
    bool m_unlimitedCursor = false;
};

} // namespace tzw

#endif // TZW_ENGINEINFO_H
