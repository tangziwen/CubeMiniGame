#ifndef TZW_GUITITLEDFRAME_H
#define TZW_GUITITLEDFRAME_H

#include "GUIFrame.h"
#include "GUINumericInput.h"
#include "GUICheckBox.h"
#include "GUIDropDown.h"
#include "GUISlider.h"
#include "GUILayout.h"
#include <unordered_map>

namespace tzw
{
class GUIWindow : public GUIFrame, public EventListener
{
  public:
    static GUIWindow* create(std::string title, vec4 color, vec2 size);
    static GUIWindow* create(std::string title, vec2 size);
    static GUIWindow* create(std::string title, vec2 preferredSize, GUIDock dock, int priority);
    static GUIWindow* createToolbar(GUIAnchor anchor, vec2 buttonSize, int priority);
    void setToolbarOffset(vec2 offset);
    // Declare the tab buttons before the item buttons in a toolbar.
    void addToolTab(std::string id, std::string caption, std::function<void()> action, bool selected);
    Button& addTool(std::string id, std::string caption, std::function<void()> action, bool selected,
                    Texture* atlas, vec2 uv0, vec2 uv1, std::string tip);
    GUIWindow();
    ~GUIWindow() override;
    GUIWindow(const GUIWindow&) = delete;
    GUIWindow& operator=(const GUIWindow&) = delete;

    static constexpr float TitleHeight = 28;
    void setTitleFont(Font* font)
    {
        m_label->setFont(font);
    }
    void setTitleStyle(vec4 background, vec4 text = vec4(1.f,1.f,1.f,1.f))
    {
        m_labelFrame->setColor(background);
        m_label->setColor(text);
    }
    std::string title() const;
    void setTitle(const std::string& title);
    void setContentSize(const vec2& size) override;
    vec2 getOuterContentSize();
    void setIsVisible(bool visible) override;
    bool onMousePress(int button, vec2 pos) override;
    bool onMouseMove(vec2 pos) override;
    bool onMouseRelease(int button, vec2 pos) override;
    bool getIsFocus() const;
    void setIsFocus(bool focus);
    bool getIsDragable() const;
    void setIsDragable(bool draggable);
    bool getIsShowCloseBtn() const;
    void setIsShowCloseBtn(bool show);
    Button* getCloseBtn();

    // Controls are children of this window. A keyed refresh retains a child's identity while its key and type
    // remain.
    Button& addButton(std::string id, std::string text, std::function<void()> click, bool selected = false);
    LabelNew& addLabel(std::string id, std::string text);
    void addNote(std::string text);
    GUITextInput& addTextInput(std::string id, std::string caption, std::string value,
                               std::function<void(const std::string&)> commit);
    GUINumberInput& addNumber(std::string id, std::string caption, float value, std::function<void(float)> commit);
    GUIIntegerInput& addInteger(std::string id, std::string caption, int value, std::function<void(int)> commit);
    GUISlider& addSlider(std::string id, std::string caption, float value, float low, float high,
                         std::function<void(float)> adjust, int precision = 2);
    GUICheckBox& addCheckBox(std::string id, std::string text, bool checked, std::function<void(bool)> change);
    GUIRadioGroup& addRadioGroup(std::string id, std::vector<GUIChoice> options, std::string selected);
    GUIDropDown& addDropDown(std::string id, std::string caption, std::vector<GUIChoice> options,
                             std::optional<std::string> selected = std::nullopt, std::string placeholder = {});
    GUITabBar& addTabs(std::string id, std::vector<GUIChoice> tabs, float minimumWidth);
    GUIListView& addList(std::string id, std::vector<GUIChoice> items,
                         std::optional<std::string> selected = std::nullopt);
    GUIItemGrid& addGrid(std::string id, std::vector<GUIChoice> items, float cellWidth,
                         std::optional<std::string> selected = std::nullopt);
    void flow(float width)
    {
        m_minimumWidth = width;
    }
    void stack()
    {
        flow(0);
    }
    void setContent(std::function<void(GUIWindow&)> content);
    void invalidate()
    {
        m_dirty = true;
    }
    void setChangeAction(std::function<void()> action)
    {
        m_changed = std::move(action);
    }
    void setCloseAction(std::function<void()> action);
    void update(bool visible);
    void logicUpdate(float dt) override;
    void resetScroll();
    void setPreferredSize(vec2 size);
    void setDock(GUIDock dock);
    void setModal(bool modal);

  protected:
    void initLabel();
    void initCloseBtn();
    void initBorders();
    void adjustBorders();
    void adjustCloseBtn();

  private:
    friend class GUIWindowMgr;
    void enableLayout();
    void refreshContent();
    void layoutContent();
    void layoutTools();
    void updateTools(float dt);
    void scroll(int delta);
    bool contains(vec2 pos);
    Button* buttonAt(vec2 pos);
    void changed();

    struct Child
    {
        Drawable2D* widget = nullptr;
        float minimumWidth = 0;
        bool included = false;
    };
    template <class T, class Create> T& control(std::string id, Create create);
    void removeControl(Child& child);
    void bindChoices(GUIChoiceGroup& group, std::vector<GUIChoice> items, float width,
                     const std::optional<std::string>& selected);

    LabelNew* m_label = nullptr;
    GUIFrame* m_labelFrame = nullptr;
    Button* m_closeBtn = nullptr;
    GUIFrame* m_borders[4]{};
    std::string m_title;
    bool m_isFocus = false, m_isDragable = true, m_isShowCloseBtn = true, m_isDraging = false;
    vec2 m_preMousePos;

    std::unordered_map<std::string, Child> m_controls;
    std::vector<Child*> m_order, m_cells;
    GUIFlowLayout m_layout;
    std::function<void(GUIWindow&)> m_content;
    std::function<void()> m_changed;
    GUIAnchor m_anchor;
    vec2 m_buttonSize;
    int m_toolTabs = 0;
    GUIFrame* m_tooltip = nullptr;
    LabelNew* m_tipText = nullptr;
    std::string m_hoverId;
    float m_hoverTime = 0, m_openTime = 0;
    GUIDock m_dock = GUIDock::Center;
    vec2 m_preferredSize, m_viewport;
    float m_minimumWidth = 0;
    int m_priority = 0, m_first = 0, m_visibleRows = 0, m_note = 0;
    bool m_layoutEnabled = false, m_docked = false, m_moved = false, m_modal = false;
    bool m_dirty = false, m_layoutDirty = true, m_newContent = false;
};
}
#endif
