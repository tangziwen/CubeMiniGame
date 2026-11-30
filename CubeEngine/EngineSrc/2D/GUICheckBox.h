#pragma once
#include "Button.h"
#include "GUIShape.h"

namespace tzw
{
class GUICheckBox : public Button
{
  public:
    static GUICheckBox* create(std::string text = {});
    void setChecked(bool checked);
    bool isChecked() const
    {
        return m_checked;
    }
    void setOnChanged(std::function<void(bool)> changed)
    {
        m_changed = std::move(changed);
    }
    void setContentSize(const vec2& size) override;
    void setEnable(bool enabled) override;

  protected:
    void initIndicator(std::string text, GUIShape::Kind kind);
    virtual void activate();
    void notifyChecked(bool checked);

  private:
    GUIShape* m_outline = nullptr;
    GUIShape* m_mark = nullptr;
    bool m_checked = false;
    std::function<void(bool)> m_changed;
};
}
