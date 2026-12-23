#ifndef TZW_GLFW_BACKEND_H
#define TZW_GLFW_BACKEND_H

#include "../WindowBackEnd.h"
#define NOMINMAX

class GLFWwindow;
struct GLFWmonitor;
struct GLFWcursor;
namespace tzw {

class GLFW_BackEnd : public WindowBackEnd
{
public:
    void prepare(int width, int height, WindowMode mode) override;
    void run() override;
    void setCursorImage(unsigned char* rgba, int width, int height, int hotX, int hotY) override;
    std::string clipboardText() const override;
    void setClipboardText(const std::string& text) override;
    GLFW_BackEnd();
	void setUnlimitedCursor(bool enable) override;
	void getMousePos(double* posX, double* posY) override;
	int getMouseButton(int buttonMode) override;
	void setWinSize(int width, int height) override;
	void changeScreenSetting(int w, int h, WindowMode mode) override;
private:
    GLFWwindow * m_window;
    GLFWcursor* m_cursor = nullptr;
	GLFWmonitor* currentMonitor() const;
    int m_windowedX = 0, m_windowedY = 0;
    WindowMode m_mode = WindowMode::Windowed;
};

} // namespace tzw

#endif // TZW_GLFW_BACKEND_H
