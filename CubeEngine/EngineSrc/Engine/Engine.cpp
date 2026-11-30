#include "Engine.h"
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
#include <rapidjson/rapidjson.h>
#define CLOCKS_TO_MS(c) int((c * 1.0f)/CLOCKS_PER_SEC * 1000 + 0.5f)
#include "Collision/PhysicsMgr.h"
#include "Utility/log/Log.h"
#include "BackEnd/RenderBackEnd.h"
#include "Utility/file/Tfile.h"
#include "rapidjson/document.h"


#include "Base/uuid4.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/filewritestream.h"
#include "rapidjson/prettywriter.h"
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
	int length = 32;
	char str[32];
	GetCurrentDirectory(length,str);
	return str;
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

void Engine::loadConfig()
{
	rapidjson::Document doc;

	auto data = Tfile::shared()->getData("config.json",true);
	doc.Parse<rapidjson::kParseDefaultFlags>(data.getString().c_str());
	if (doc.HasParseError())
	{
			tlog("[error] get json data err! %s %d offset %d",
				"config.json",
				doc.GetParseError(),
				doc.GetErrorOffset());
		return;
	}
	auto width = doc["width"].GetInt();
	auto height = doc["height"].GetInt();
	m_configuredSize = vec2(width, height);
	m_windowWidth = width;
	m_windowHeight = height;
	if (doc.HasMember("ShadowEnable") && doc["ShadowEnable"].IsBool())
		GraphicsRenderer::shared()->renderSettings().setShadowsEnabled(doc["ShadowEnable"].GetBool());
	auto enable3D = doc["3DEnable"].GetBool();
	auto enable2D = doc["2DEnable"].GetBool();
	//RenderBackEnd::shared()->setIsCheckGL(doc["IsGraphicsDebugCheck"].GetBool());
	VKRenderBackEnd::shared()->setIsEnableValidation(doc["IsGraphicsDebugCheck"].GetBool());
	m_windowMode = doc["IsFullScreen"].GetBool() ? WindowMode::Fullscreen : WindowMode::Windowed;
    if (doc.HasMember("BorderlessFullscreen") && doc["BorderlessFullscreen"].IsBool() && doc["BorderlessFullscreen"].GetBool())
        m_windowMode = WindowMode::Borderless;

	// TranslationMgr::shared()->load(doc["Language"].GetString()); 
}

void Engine::saveConfig()
{
	rapidjson::Document doc;

	auto data = Tfile::shared()->getData("config.json",true);
	doc.Parse<rapidjson::kParseDefaultFlags>(data.getString().c_str());
	if (doc.HasParseError())
	{
			tlog("[error] get json data err! %s %d offset %d",
				"config.json",
				doc.GetParseError(),
				doc.GetErrorOffset());
		return;
	}
	doc["width"].SetInt(m_configuredSize.x);
	doc["height"].SetInt(m_configuredSize.y);

	/*
	doc["3DEnable"].SetBool(Renderer::shared()->enable3DRender());
	doc["2DEnable"].SetBool(Renderer::shared()->enableGUIRender());

	doc["SkyEnable"].SetBool(Renderer::shared()->isSkyEnable());
	doc["FogEnable"].SetBool(Renderer::shared()->isFogEnable());
	doc["SSAOEnable"].SetBool(Renderer::shared()->isSsaoEnable());
	doc["BloomEnable"].SetBool(Renderer::shared()->isBloomEnable());
	doc["HDREnable"].SetBool(Renderer::shared()->isHdrEnable());
	doc["AAEnable"].SetBool(Renderer::shared()->isAaEnable());
	*/
	if (!doc.HasMember("ShadowEnable"))
		doc.AddMember("ShadowEnable", true, doc.GetAllocator());
	doc["ShadowEnable"].SetBool(GraphicsRenderer::shared()->renderSettings().shadowsEnabled());
	doc["IsGraphicsDebugCheck"].SetBool(RenderBackEnd::shared()->isCheckGL());
	
	doc["IsFullScreen"].SetBool(isIsFullScreen());
    if (!doc.HasMember("BorderlessFullscreen"))
        doc.AddMember("BorderlessFullscreen", false, doc.GetAllocator());
    doc["BorderlessFullscreen"].SetBool(m_windowMode == WindowMode::Borderless);

	auto thestr = TranslationMgr::shared()->getCurrLanguage();
	doc["Language"].SetString(rapidjson::StringRef(thestr));
	rapidjson::StringBuffer buffer;
	auto file = fopen("config.json", "w");
	char writeBuffer[65536];
	rapidjson::FileWriteStream stream(file, writeBuffer, sizeof(writeBuffer));
	rapidjson::PrettyWriter<rapidjson::FileWriteStream> writer(stream);
	writer.SetIndent('\t', 1);
	doc.Accept(writer);
	fclose(file);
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

std::string Engine::getFilePath(std::string path)
{
    return "./Res/" + path;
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

	
	shared()->loadConfig();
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

void Engine::preSetting()
{
	TbaseMath::initRandomEngine();
	Tfile::shared()->addSearchPath("./Asset/");
	Tfile::shared()->addSearchPath("./");
	Tfile::shared()->addSearchZip("Asset.pkg");

	SetUnhandledExceptionFilter((LPTOP_LEVEL_EXCEPTION_FILTER)ApplicationCrashHandler);
}
} // namespace tzw

