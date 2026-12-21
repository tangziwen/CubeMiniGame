#include "Engine.h"
#include "EngineConfig.h"
#include "Base/TranslationMgr.h"
#include "../Scene/SceneMgr.h"
#include "../Texture/TextureMgr.h"
#include "../Game/ConsolePanel.h"
#include "../BackEnd/RenderBackEndBase.h"
#include "../Event/EventMgr.h"
#include "time.h"
#include "EngineSrc/3D/Effect/EffectMgr.h"
#include "WorkerThreadSystem.h"
#include "AudioSystem/AudioSystem.h"
#include <windows.h>
#include "ScriptPy/ScriptPyMgr.h"
#include "2D/IMGUISystem.h"
#define CLOCKS_TO_MS(c) int((c * 1.0f)/CLOCKS_PER_SEC * 1000 + 0.5f)
#include "Collision/PhysicsMgr.h"
#include "Utility/log/Log.h"
#include "BackEnd/RenderBackEnd.h"
#include "Utility/file/Tfile.h"
#include "Base/uuid4.h"
#include "Base/TimerMgr.h"
#include "DebugSystem.h"
#include "BackEnd/VkRenderBackEnd.h"
#include "Rendering/GraphicsRenderer.h"
#include "Rendering/GameViewport.h"
#include <windows.h>
#include <DbgHelp.h>
#include "Scene/SceneCuller.h"
#include "Utility/math/TbaseMath.h"
namespace tzw {

namespace
{
std::filesystem::path findRootDir()
{
    std::wstring executable(512, L'\0');
    for (;;)
    {
        const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
        if (!length)
        {
            tlogError("Cannot locate executable (Windows error %lu)", GetLastError());
            return {};
        }
        if (length < executable.size())
        {
            executable.resize(length);
            break;
        }
        executable.resize(executable.size() * 2);
    }

    std::filesystem::path dir = std::filesystem::path(executable).parent_path();
    for (;;)
    {
        const std::filesystem::path configPath = dir / EngineConfig::FILE_NAME;
        std::error_code error;
        if (std::filesystem::is_regular_file(configPath, error))
            return dir;
        if (error && error != std::errc::no_such_file_or_directory)
        {
            tlogError("Cannot check %s: %s", configPath.u8string().c_str(), error.message().c_str());
            return {};
        }
        if (dir == dir.parent_path())
            break;
        dir = dir.parent_path();
    }
    tlogError("Cannot find %s above %s", EngineConfig::FILE_NAME, std::filesystem::path(executable).u8string().c_str());
    return {};
}
}

Engine * Engine::m_instance = nullptr;

Engine *Engine::shared()
{
    if(!m_instance)
    {
        m_instance = new Engine();
    }
    return m_instance;
}

Engine::Engine(): m_winBackEnd(nullptr)
	{
		m_isEnableOutLine = false;
	}

bool Engine::isIsFullScreen() const
{
	return m_windowMode != WindowMode::Windowed;
}

void Engine::setIsFullScreen(const bool isFullScreen)
{
	changeScreenSetting(m_configuredSize.x, m_configuredSize.y, isFullScreen);
}

void Engine::setRenderDeviceType(RenderDeviceType newType)
{
	m_type = newType;
}

RenderDeviceType Engine::getRenderDeviceType()
{
	return m_type;
}

bool Engine::getIsEnableOutLine() const
{
    return m_isEnableOutLine;
}

void Engine::setIsEnableOutLine(bool isEnableOutLine)
{
	m_isEnableOutLine = isEnableOutLine;
}

void Engine::setClearColor(float r, float g, float b)
{
	RenderBackEnd::shared()->setClearColor(r, g, b);
}

void Engine::setUnlimitedCursor(bool enable)
{
    m_unlimitedCursor = enable;
    refreshCursorMode();
}

void Engine::setGameViewport(GameViewport* viewport)
{
    m_gameViewport = viewport;
    if (viewport) viewport->updateLayout(framebufferSize());
    refreshCursorMode();
}

void Engine::refreshCursorMode()
{
    m_winBackEnd->setUnlimitedCursor(m_unlimitedCursor && (!m_gameViewport || m_gameViewport->hasGameFocus()));
}

std::string Engine::getWorkingDirectory()
{
    return std::filesystem::current_path().u8string();
}

int Engine::getMouseButton(int mouseButton)
{
    if (m_gameViewport) return m_gameViewport->isGameButtonDown(mouseButton);
    return windowMouseButton(mouseButton);
}

int Engine::windowMouseButton(int button) const
{
    return m_winBackEnd->getMouseButton(button);
}

bool Engine::loadConfig(const std::filesystem::path& rootDir)
{
    std::filesystem::path root = rootDir.empty() ? m_rootDir : std::filesystem::absolute(rootDir).lexically_normal();
    if (root.empty())
        root = findRootDir();

    EngineConfig config;
    if (root.empty() || !config.unserialize(root))
        return false;

    m_rootDir = root;
    Tfile* files = Tfile::shared();
    files->clearSearchPaths();
    for (const AssetSearchPath& path : config.m_searchPaths)
    {
        const std::string fullPath = (m_rootDir / std::filesystem::u8path(path.m_path)).lexically_normal().generic_u8string();
        if (path.m_type == AssetPathType::Package)
            files->addSearchZip(fullPath);
        else
            files->addSearchPath(fullPath);
    }

    m_configuredSize = vec2(config.m_width, config.m_height);
    m_windowWidth = config.m_width;
    m_windowHeight = config.m_height;
    m_windowMode = config.m_windowMode;
    GraphicsRenderer::shared()->renderSettings() = config.m_renderSettings;
    VKRenderBackEnd::shared()->setIsEnableValidation(config.m_isGraphicsDebugCheck);
    VKRenderBackEnd::shared()->setShaderDebugOptions(config.m_shaderDebug);

    if (files->isExist("Translation/" + config.m_language + ".json"))
        TranslationMgr::shared()->load(config.m_language);
    else
        tlogError("Cannot find Translation/%s.json for Localization.Language", config.m_language.c_str());
    return true;
}

void Engine::saveConfig()
{
    if (m_rootDir.empty())
        return;

    EngineConfig config;
    config.m_width = int(m_configuredSize.x);
    config.m_height = int(m_configuredSize.y);
    config.m_windowMode = m_windowMode;
    config.m_renderSettings = GraphicsRenderer::shared()->renderSettings();
    config.m_language = TranslationMgr::shared()->getCurrLanguage();
    config.serializeOptions(m_rootDir);
}

void Engine::changeScreenSetting(int w, int h, bool fullscreen)
{
    changeScreenSetting(w, h, fullscreen ? WindowMode::Fullscreen : WindowMode::Windowed);
}

void Engine::changeScreenSetting(int w, int h, WindowMode mode)
{
    m_configuredSize = vec2(w, h);
    m_winBackEnd->changeScreenSetting(w, h, mode);
    m_windowMode = mode;
}

void Engine::onFramebufferResize(int width, int height)
{
    m_windowWidth = width;
    m_windowHeight = height;
}

RenderBackEndBase* Engine::getRenderBackEnd()
{
	return m_renderBackEnd;
}

void Engine::setRenderBackEnd(RenderBackEndBase* backend)
{
	m_renderBackEnd = backend;
}

int Engine::getDrawCallCount()
{
    return m_drawCallCount;
}

void Engine::setDrawCallCount(int drawCallCount)
{
    m_drawCallCount = drawCallCount;
}

void Engine::resetDrawCallCount()
{
    m_drawCallCount = 0;
}

void Engine::increaseVerticesIndicesCount(int v, int i)
{
    m_verticesCount += v;
    m_indicesCount += i;
}

void Engine::resetVerticesIndicesCount()
{
    m_verticesCount = 0;
    m_indicesCount = 0;
}

int Engine::getApplyRenderTime() const
{
    return m_applyRenderTime;
}

int Engine::getLogicUpdateTime() const
{
    return m_logicUpdateTime;
}

int Engine::getIndicesCount() const
{
    return m_indicesCount;
}

int Engine::getVerticesCount() const
{
    return m_verticesCount;
}


float Engine::deltaTime() const
{
    return m_deltaTime;
}


void Engine::update(float delta)
{
    m_deltaTime = delta;
    if (m_gameViewport) m_gameViewport->updateLayout(framebufferSize());
	GraphicsRenderer::shared()->preTick();
	Counter logicBefore = Counter::now();
	DebugSystem::shared()->handleDraw(delta);
	PhysicsMgr::shared()->stepSimulation(delta);
	TimerMgr::shared()->handle(delta);
	WorkerThreadSystem::shared()->mainThreadUpdate();
	if (delegate()->usesGameImGui()) IMGUISystem::shared()->NewFrame();
	EventMgr::shared()->beginFrame();
	EventMgr::shared()->dispatchQueuedKeyEvents();
	EventMgr::shared()->updateFrameListeners(delta);
    shared()->delegate()->onUpdate(delta);
    SceneMgr::shared()->doVisit();
	EventMgr::shared()->dispatchQueuedPointerEvents();
	
	AudioSystem::shared()->update();
	Counter applyRenderBefore = Counter::now();
    m_logicUpdateTime = Counter::deltaMili(logicBefore, applyRenderBefore);
	resetDrawCallCount();
	resetVerticesIndicesCount();
	GraphicsRenderer::shared()->render();
	Counter applyRenderAfter = Counter::now();
    m_applyRenderTime = Counter::deltaMili(applyRenderBefore, applyRenderAfter);
}

void Engine::onStart()
{
	initLogSystem();
	tlog("Cube-Engine By tzw%s", EngineDef::versionStr);
	RenderBackEnd::shared()->printFullDeviceInfo();
    Engine::shared()->initSingletons();
    Engine::shared()->delegate()->onStart();
	ScriptPyMgr::shared()->doScriptInit();
    const bool gameImGui = delegate()->usesGameImGui();
    if (gameImGui || gameViewport()) IMGUISystem::shared()->initGUI(gameImGui);
	AudioSystem::shared()->init();
	uuid4_init();
	//WorkerThreadSystem::shared()->init();
}

float Engine::FPS()
{
    return 1.0f/deltaTime();
}

AppEntry *Engine::delegate() const
{
    return m_delegate;
}

void Engine::setDelegate(AppEntry *delegate)
{
    m_delegate = delegate;
}

void Engine::initSingletons()
{
    SceneMgr::shared()->init();
    TextureMgr::shared();
    //Renderer::shared();
    EffectMgr::shared();
	ScriptPyMgr::shared()->init();
}

vec2 Engine::winSize() const
{
    return m_gameViewport ? m_gameViewport->imageSize() : framebufferSize();
}

vec2 Engine::getMousePos()
{
    const vec2 pos = windowMousePos();
    if (!m_gameViewport) return pos;
    return m_gameViewport->acceptsPointer(pos) ? m_gameViewport->gamePosition(pos) : vec2(-10000, -10000);
}

vec2 Engine::windowMousePos() const
{
	double x, y;
	m_winBackEnd->getMousePos(&x, &y);
	return vec2(x, y);
}

float Engine::windowHeight() const
{
    return winSize().y;
}

void Engine::setWindowSize(float w, float h)
{
    changeScreenSetting(w, h, m_windowMode);
}

float Engine::windowWidth() const
{
    return winSize().x;
}

int Engine::run(int argc, char *argv[], AppEntry * delegate)
{
    shared()->setDelegate(delegate);

	
	shared()->m_winBackEnd = WindowBackEndMgr::shared()->getWindowBackEnd(TZW_WINDOW_GLFW);
	shared()->m_winBackEnd->prepare(shared()->windowWidth(), shared()->windowHeight(), shared()->m_windowMode);
	shared()->m_winBackEnd->run();
    return 0;
}


void CreateDumpFile(const TCHAR *lpstrDumpFilePathName, EXCEPTION_POINTERS *pException)
{
    // ����Dump�ļ�
    HANDLE hDumpFile = CreateFile(lpstrDumpFilePathName, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

    // Dump��Ϣ
    //
    MINIDUMP_EXCEPTION_INFORMATION dumpInfo;
    dumpInfo.ExceptionPointers = pException;
    dumpInfo.ThreadId = GetCurrentThreadId();
    dumpInfo.ClientPointers = TRUE;

    // д��Dump�ļ�����
    //
    MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hDumpFile, MiniDumpNormal, &dumpInfo, NULL, NULL);

    CloseHandle(hDumpFile);
}

// ����Unhandled Exception�Ļص�����
//
LONG ApplicationCrashHandler(EXCEPTION_POINTERS *pException)
{

    CreateDumpFile(TEXT("last.dmp"), pException);
    FatalAppExit(-1, TEXT("Sorry, it crashed, please send the dump file to me(tzwtangziwen@163.com)"));

    return EXCEPTION_EXECUTE_HANDLER;
}

bool Engine::preSetting(const std::filesystem::path& rootDir)
{
	TbaseMath::initRandomEngine();
	SetUnhandledExceptionFilter((LPTOP_LEVEL_EXCEPTION_FILTER)ApplicationCrashHandler);
	return shared()->loadConfig(rootDir);
}
} // namespace tzw

