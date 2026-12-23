#ifndef TZW_WINDOWBACKEND_H
#define TZW_WINDOWBACKEND_H

#include "../Engine/EngineDef.h"
namespace tzw {
class WindowBackEnd
{
public:
	virtual ~WindowBackEnd() = default;
	WindowBackEnd();
	virtual void prepare(int width, int height, WindowMode mode);
    virtual void run();
    // RGBA8, top row first. The window copies the pixels. Null restores its default pointer.
    virtual void setCursorImage(unsigned char* rgba, int width, int height, int hotX, int hotY) {}
    virtual std::string clipboardText() const { return {}; }
    virtual void setClipboardText(const std::string&) {}
	virtual void setUnlimitedCursor(bool enable);
	virtual void getMousePos(double* posX, double* posY);
	virtual int getMouseButton(int button);
	virtual void setWinSize(int width, int height);
	virtual void changeScreenSetting(int w, int h, WindowMode mode);
private:
};

} // namespace tzw

#endif // TZW_WINDOWBACKEND_H
