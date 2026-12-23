
#include "GLFW_BackEnd.h"
#include "../../Scene/SceneMgr.h"
#include "../RenderBackEnd.h"
#include "EngineSrc/BackEnd/AbstractDevice.h"
#include "GL/glew.h"
#define NOMINMAX
#define VK_USE_PLATFORM_WIN32_KHR
#include "vulkan/vulkan.h"
#include "vulkan/vk_sdk_platform.h"
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include "GLFW/glfw3.h"
#include "GLFW/glfw3native.h"
#include <algorithm>
#include "Engine/Engine.h"
#include "Rendering/GraphicsRenderer.h"
#include "EngineSrc/BackEnd/VkRenderBackEnd.h"

const bool g_isuesVulkan = true;
namespace tzw {

void GLFW_BackEnd::setCursorImage(unsigned char* rgba, int width, int height, int hotX, int hotY)
{
    GLFWimage image{width, height, rgba};
    auto* next = rgba ? glfwCreateCursor(&image, hotX, hotY) : nullptr;
    glfwSetCursor(m_window, next);
    if (m_cursor)
        glfwDestroyCursor(m_cursor);
    m_cursor = next;
}

std::string GLFW_BackEnd::clipboardText() const
{
    const char* value = glfwGetClipboardString(m_window);
    return value ? value : "";
}
void GLFW_BackEnd::setClipboardText(const std::string& text)
{
    glfwSetClipboardString(m_window,text.c_str());
}

static void
error_callback(int error, const char* description)
{
  fputs(description, stderr);
}

static void
cursor_position_callback(GLFWwindow* window, double xpos, double ypos)
{
  AbstractDevice::shared()->mouseMoveEvent(vec2(xpos, ypos));
}

static void
mouse_button_callback(GLFWwindow* window, int button, int action, int mods)
{
  double x, y;
  glfwGetCursorPos(window, &x, &y);
  if (glfwGetInputMode(window, GLFW_CURSOR) != GLFW_CURSOR_DISABLED)
  {
    // Use the queued click's position. During a fast drag the live cursor may have left the handle.
    const DWORD packed = GetMessagePos();
    POINT point = {static_cast<short>(LOWORD(packed)), static_cast<short>(HIWORD(packed))};
    if (ScreenToClient(glfwGetWin32Window(window), &point))
    {
      x = point.x;
      y = point.y;
    }
  }
  switch (action) {
    case GLFW_PRESS:
      AbstractDevice::shared()->mousePressEvent(button, vec2(x, y));
      break;
    case GLFW_RELEASE:
      AbstractDevice::shared()->mouseReleaseEvent(button, vec2(x, y));
      break;
    default:
      break;
  }
}

static void
key_callback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
  std::string theStr = "";
  switch (action) {
    case GLFW_PRESS: {
      AbstractDevice::shared()->keyPressEvent(key);
    } break;
    case GLFW_RELEASE: {
      AbstractDevice::shared()->keyReleaseEvent(key);
    } break;
    default:
      break;
  }
  // if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
  //    glfwSetWindowShouldClose(window, GL_TRUE);
}

static void
char_callback(GLFWwindow*, unsigned int theChar)
{
  AbstractDevice::shared()->charInputEvent(theChar);
}

static void
scroll_callback(GLFWwindow* window, double xoffset, double yoffset)
{
  AbstractDevice::shared()->scrollEvent(xoffset, yoffset);
}



void
GLFW_BackEnd::prepare(int width, int height, WindowMode mode)
{
	if (!glfwInit()) 
	{
		exit(EXIT_FAILURE);
	}
    bool isVulkanAvabile = false;
    if (glfwVulkanSupported())
    {
        // Vulkan is available, at least for compute
        printf("vulkan is avalable\n");
        isVulkanAvabile = true;
    }

    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    if(isVulkanAvabile && EngineDef::isUseVulkan)
    {
        //disable init opengl
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    }
	m_window = glfwCreateWindow(width, height, EngineDef::versionStr, nullptr, nullptr);
    if (!m_window)
    {
        const char* error = nullptr;
        glfwGetError(&error);
        fprintf(stderr, "Failed to create GLFW window: %s\n", error ? error : "unknown error");
        exit(EXIT_FAILURE);
    }
    auto primary = glfwGetPrimaryMonitor();
    auto desktop = primary ? glfwGetVideoMode(primary) : nullptr;
    if (desktop)
    {
        glfwGetMonitorPos(primary, &m_windowedX, &m_windowedY);
        m_windowedX += (desktop->width - width) / 2;
        m_windowedY += (desktop->height - height) / 2;
    }
    glfwSetWindowPos(m_window, m_windowedX, m_windowedY);
    changeScreenSetting(width, height, mode);
    glfwShowWindow(m_window);
    glfwGetFramebufferSize(m_window, &width, &height);
    Engine::shared()->onFramebufferResize(width, height);
    if(isVulkanAvabile && EngineDef::isUseVulkan)
    {
        AbstractDevice::shared()->setRenderDevice(RenderDeviceType::Vulkan_Device);
    }else{
        AbstractDevice::shared()->setRenderDevice(RenderDeviceType::OpenGl_Device);
    }
    AbstractDevice::shared()->createRenderBackEnd(m_window);
    if (AbstractDevice::shared()->getRenderDeviceType() == RenderDeviceType::OpenGl_Device)
        glfwSwapInterval(0);
	glfwSetKeyCallback(m_window, key_callback);
	glfwSetCharCallback(m_window, char_callback);
	glfwSetScrollCallback(m_window, scroll_callback);

	glfwSetMouseButtonCallback(m_window, mouse_button_callback);
	glfwSetCursorPosCallback(m_window, cursor_position_callback);
	AbstractDevice::shared()->init(width, height);

	//disable input method
	auto winHandle = glfwGetWin32Window(m_window);
	auto ime_handle = ImmAssociateContext(winHandle,0);
}

void
GLFW_BackEnd::run()
{
  while (!glfwWindowShouldClose(m_window)) {
      if (glfwGetWindowAttrib(m_window, GLFW_ICONIFIED))
      {
          glfwWaitEvents();
          continue;
      }
      if(AbstractDevice::shared()->getRenderDeviceType() == RenderDeviceType::OpenGl_Device)
      {
          AbstractDevice::shared()->update();
          glfwSwapBuffers(m_window);
      }
      else{
        AbstractDevice::shared()->update();
      }
    glfwPollEvents();
  }
  GraphicsRenderer::shared()->shutdown();
  setCursorImage(nullptr, 0, 0, 0, 0);
  glfwDestroyWindow(m_window);
  glfwTerminate();
  exit(EXIT_SUCCESS);
}

GLFW_BackEnd::GLFW_BackEnd()
  : m_window(nullptr)
{}

void
GLFW_BackEnd::setUnlimitedCursor(bool enable)
{
  if (enable) {
    glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
  } else {
    glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
  }
}

void
GLFW_BackEnd::getMousePos(double* posX, double* posY)
{
  glfwGetCursorPos(m_window, posX, posY);
}

int
GLFW_BackEnd::getMouseButton(int buttonMode)
{
  return glfwGetMouseButton(m_window, buttonMode);
}

void
GLFW_BackEnd::setWinSize(int width, int height)
{
    glfwSetWindowSize(m_window, width, height);
}

GLFWmonitor* GLFW_BackEnd::currentMonitor() const
{
    if (auto monitor = glfwGetWindowMonitor(m_window)) return monitor;
    int x, y, width, height, count;
    glfwGetWindowPos(m_window, &x, &y);
    glfwGetWindowSize(m_window, &width, &height);
    auto monitors = glfwGetMonitors(&count);
    auto best = glfwGetPrimaryMonitor();
    int bestArea = 0;
    for (int i = 0; i < count; ++i)
    {
        auto mode = glfwGetVideoMode(monitors[i]);
        if (!mode) continue;
        int mx, my;
        glfwGetMonitorPos(monitors[i], &mx, &my);
        int w = std::min(x + width, mx + mode->width) - std::max(x, mx);
        int h = std::min(y + height, my + mode->height) - std::max(y, my);
        int area = std::max(w, 0) * std::max(h, 0);
        if (area > bestArea)
        {
            best = monitors[i];
            bestArea = area;
        }
    }
    return best;
}

void GLFW_BackEnd::changeScreenSetting(int w, int h, WindowMode mode)
{
    auto monitor = currentMonitor();
    if (m_mode == WindowMode::Windowed)
        glfwGetWindowPos(m_window, &m_windowedX, &m_windowedY);

    if (mode == WindowMode::Fullscreen && monitor)
    {
        auto videoMode = glfwGetVideoMode(monitor);
        glfwSetWindowMonitor(m_window, monitor, 0, 0, w, h, videoMode ? videoMode->refreshRate : GLFW_DONT_CARE);
    }
    else
    {
        // Leaving monitor-bound fullscreen restores its desktop video mode.
        if (glfwGetWindowMonitor(m_window))
            glfwSetWindowMonitor(m_window, nullptr, m_windowedX, m_windowedY, w, h, GLFW_DONT_CARE);
        int x = m_windowedX, y = m_windowedY;
        if (mode == WindowMode::Borderless && monitor)
        {
            if (auto desktop = glfwGetVideoMode(monitor))
            {
                glfwGetMonitorPos(monitor, &x, &y);
                w = desktop->width;
                h = desktop->height;
            }
        }
        glfwSetWindowAttrib(m_window, GLFW_DECORATED, mode != WindowMode::Borderless);
        glfwSetWindowMonitor(m_window, nullptr, x, y, w, h, GLFW_DONT_CARE);
    }
    m_mode = mode;
}
} // namespace tzw
