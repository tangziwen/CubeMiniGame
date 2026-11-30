#pragma once

#include "Button.h"

// A single-line edit owns its draft and caret until it commits or loses focus.
namespace tzw
{
class GUITextInput : public Button
{
  public:
    static GUITextInput* create();
    ~GUITextInput() override;
    void bind(std::string caption, std::string value, std::function<void(const std::string&)> commit);
    void setEnable(bool enabled) override;
    void beginEdit();
    void finishEdit(bool commit);
    bool onKeyPress(int key) override;
    bool handleKey(int key, bool controlDown);
    bool onCharInput(unsigned int c) override;
    bool isEditing() const
    {
        return m_editing;
    }
    std::function<bool(int, std::string&)> editKey;

  protected:
    void initInput();
    virtual bool normalizeValue(std::string&) {return true;}
  private:
    void display();
    std::string m_caption, m_value, m_draft;
    std::function<void(const std::string&)> m_commit;
    size_t m_cursor = 0;
    bool m_replace = false, m_editing = false;
};
}
