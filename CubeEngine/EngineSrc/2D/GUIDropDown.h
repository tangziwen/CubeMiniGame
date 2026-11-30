#pragma once
#include "GUIListView.h"
#include "GUIShape.h"
namespace tzw
{
class GUIDropDown : public Button
{
  public:
    static GUIDropDown* create();
    ~GUIDropDown() override;
    void bind(std::string caption, std::vector<GUIChoice> items,
              std::optional<std::string> selected = std::nullopt, std::string placeholder = {});
    const std::string& selectedId() const
    {
        return m_list->selectedId();
    }
    void setSelected(std::string id);
    void setOnSelected(std::function<void()> callback)
    {
        m_changed = std::move(callback);
    }
    bool isExpanded() const;
    void expand();
    void collapse();
    void setContentSize(const vec2& size) override;
    void setEnable(bool enabled) override;

  private:
    friend class GUIWindowMgr;
    void display();
    void positionPopup();
    bool containsPopup(vec2 p) const;
    void scrollPopup(int delta);
    GUIShape* m_arrow = nullptr;
    class PopupFrame;
    PopupFrame* m_popup = nullptr;
    GUIListView* m_list = nullptr;
    std::string m_caption, m_placeholder;
    int m_first = 0, m_shown = 0;
    std::function<void()> m_changed;
};
}
