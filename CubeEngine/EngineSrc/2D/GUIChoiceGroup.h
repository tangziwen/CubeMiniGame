#pragma once
#include "Button.h"
#include "GUILayout.h"
#include <optional>
#include <unordered_map>

namespace tzw
{
// Items describe application data. Each group owns the corresponding child buttons.
struct GUIChoice
{
    std::string id, caption;
    std::function<void()> activate;
    bool enabled = true;
    Texture* icon = nullptr;
    vec2 uv0{0, 0}, uv1{1, 1};
    std::optional<vec4> swatch;
    vec4 textColor{1, 1, 1, 1};
};

class GUIChoiceGroup : public Drawable2D
{
  public:
    void useWindowInput();
    void setItems(std::vector<GUIChoice> items);
    void setSelected(std::string id);
    const std::string& selectedId() const
    {
        return m_selected;
    }
    int selectedIndex() const;
    const std::vector<GUIChoice>& items() const
    {
        return m_items;
    }
    void setOnSelected(std::function<void()> callback)
    {
        m_onSelected = std::move(callback);
    }
    void setCellWidth(float width);
    int measureRows(float width);
    void showRows(float width, int first, int count, float rowHeight, float bottom = 0);
    void setContentSize(const vec2& size) override;
    Button* buttonAt(vec2 pos) const;

  protected:
    virtual Button* createItem();
    virtual void styleItem(Button& button, const GUIChoice& choice, bool selected);
    virtual bool selectsFirstItem() const
    {
        return false;
    }
    void activateItem(const std::string& id);

  private:
    void updateSelection();
    void arrange(float width);
    bool m_windowInput = false;
    std::string m_selected;
    std::vector<GUIChoice> m_items;
    std::unordered_map<std::string, Button*> m_buttons;
    GUIFlowLayout m_layout;
    float m_cellWidth = 0, m_layoutWidth = -1;
    int m_rowsShown = -1, m_firstRow = -1;
    float m_rowHeight = 0, m_bottom = 0;
    std::function<void()> m_onSelected;
};

class GUIRadioGroup : public GUIChoiceGroup
{
  public:
    static GUIRadioGroup* create()
    {
        return new GUIRadioGroup();
    }

  protected:
    Button* createItem() override;
    void styleItem(Button& button, const GUIChoice& choice, bool checked) override;
};
class GUITabBar : public GUIChoiceGroup
{
  public:
    static GUITabBar* create()
    {
        return new GUITabBar();
    }

  protected:
    bool selectsFirstItem() const override
    {
        return true;
    }
};
class GUIItemGrid : public GUIChoiceGroup
{
  public:
    static GUIItemGrid* create()
    {
        return new GUIItemGrid();
    }
};
}
