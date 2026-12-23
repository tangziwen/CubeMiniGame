#ifndef TZW_BUTTON_H
#define TZW_BUTTON_H
#include "../2D/GUIFrame.h"
#include "../2D/LabelNew.h"
#include "../Event/Event.h"
#include "../Interface/Drawable2D.h"
#include <functional>
namespace tzw {

class Sprite;
class Button: public Drawable2D,public EventListener
{
public:
    enum class Type
    {
        SimpleText,
        SimpleFrame,
    };
    Button();
    ~Button() override;
    void setCaption(const std::string& text);
    void setIcon(Texture* texture, vec2 uv0={0,0}, vec2 uv1={1,1});
    void setToolStyle(bool selected, const std::string& tip);
    void updateToolStyle(bool hover, bool pressed);
    const std::string& tip() const { return m_tip; }
    void fitCaptionToFrame() { m_fitCaption=true; fitCaption(); }
    static Button * create(std::string str, Font* font = nullptr);
    static Button * create(vec4 color,vec2 Size);
    void setStr(std::string str);
	bool onMouseRelease(int button,vec2 pos) override;
	bool onMousePress(int button,vec2 pos) override;
	bool onMouseMove(vec2 pos) override;
    std::function<void (Button *)> onBtnClicked() const;
    void setOnBtnClicked(const std::function<void (Button *)> &onBtnClicked);
	void setContentSize(const vec2 &getContentSize) override;
    virtual vec2 getContentSize();
    LabelNew *getLabel() const;
    vec2 getFrameSize();
    void setFrameSize(vec2 size);
    void manualTrigger();

    GUIFrame *getFrameBG() const;
    virtual void setEnable(bool isEnable);
    bool isEnable() {return m_enable;};
protected:
    void setCaptionInset(float inset, float endInset=3) {m_captionInset=inset; m_captionEndInset=endInset;}
    void setButtonFrameVisible(bool visible);
    void initText(const std::string& text, Font* font);
private:
    void fitCaption();
    Sprite* m_icon=nullptr;
    bool m_fitCaption=false;
    bool m_tool = false, m_selected = false;
    std::string m_tip;
    float m_captionInset=4, m_captionEndInset=3;
    void init();
    void adjustBorders();
    void initBorders();
    GUIFrame * m_borders[4];
    Type m_type;
    std::function <void(Button *)> m_onBtnClicked;
    bool m_isTouched;
    GUIFrame * m_frameBG;
    LabelNew * m_label = nullptr;
	int m_evtBtn;
	vec2 m_evtPos;
    bool m_enable = true;
};

} // namespace tzw

#endif // TZW_BUTTON_H
