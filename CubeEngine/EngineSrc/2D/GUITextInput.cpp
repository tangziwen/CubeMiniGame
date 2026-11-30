#include "GUITextInput.h"
#include "GUIWindowMgr.h"
#include "Engine/Engine.h"
#include "Font/FontMgr.h"
#include <algorithm>

namespace tzw
{
namespace
{
size_t previousChar(const std::string& text, size_t pos)
{
    if (pos)
        --pos;
    while (pos && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80)
        --pos;
    return pos;
}
size_t nextChar(const std::string& text, size_t pos)
{
    if (pos < text.size())
        ++pos;
    while (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80)
        ++pos;
    return pos;
}
}
GUITextInput* GUITextInput::create()
{
    auto* input = new GUITextInput();
    input->initInput();
    return input;
}
void GUITextInput::initInput()
{
    initText(" ", FontMgr::shared()->getSmallFont());
    fitCaptionToFrame();
    setContentSize({160, 22});
    GUIWindowMgr::shared()->windowLayer();
    setOnBtnClicked([this](Button*) { GUIWindowMgr::shared()->focusText(this); });
}
GUITextInput::~GUITextInput()
{
    if (GUIWindowMgr::shared()->focusedText() == this)
        GUIWindowMgr::shared()->focusText(nullptr, false);
}
void GUITextInput::bind(std::string caption, std::string value, std::function<void(const std::string&)> commit)
{
    m_caption = std::move(caption);
    m_value = std::move(value);
    m_commit = std::move(commit);
    display();
}
void GUITextInput::display()
{
    setCaption(m_caption + "   " +
               (m_editing ? m_draft.substr(0, m_cursor) + "|" + m_draft.substr(m_cursor) : m_value));
}
void GUITextInput::setEnable(bool enabled)
{
    Button::setEnable(enabled);
    if (!enabled && isEditing())
        GUIWindowMgr::shared()->focusText(nullptr, false);
}
void GUITextInput::beginEdit()
{
    m_editing = true;
    m_draft = m_value;
    m_cursor = m_draft.size();
    m_replace = true;
    display();
}
void GUITextInput::finishEdit(bool commit)
{
    m_editing = false;
    bool changed = commit && isEnable() && m_value != m_draft;
    if (changed)
        changed = normalizeValue(m_draft) && m_value != m_draft;
    if (changed)
        m_value = m_draft;
    display();
    auto apply = m_commit;
    auto value = m_value;
    if (changed && apply)
        apply(value);
}
bool GUITextInput::onKeyPress(int key)
{
    return handleKey(key, GUIWindowMgr::shared()->controlDown());
}
bool GUITextInput::handleKey(int key, bool controlDown)
{
    if (!m_editing || !isEnable())
        return false;
    auto& text = m_draft;
    auto& cursor = m_cursor;
    auto custom = editKey;
    if (custom && custom(key, text))
    {
        cursor = text.size();
        m_replace = false;
        display();
        return true;
    }
    else if (controlDown && (key == TZW_KEY_A || key == TZW_KEY_C || key == TZW_KEY_X || key == TZW_KEY_V))
    {
        if (key == TZW_KEY_A)
            m_replace = true;
        if ((key == TZW_KEY_C || key == TZW_KEY_X) && m_replace)
        {
            Engine::shared()->setClipboardText(text);
            if (key == TZW_KEY_X)
            {
                text.clear();
                cursor = 0;
                m_replace = false;
            }
        }
        if (key == TZW_KEY_V)
        {
            auto paste = Engine::shared()->clipboardText();
            paste.erase(std::remove_if(paste.begin(), paste.end(), [](char c) { return c == '\n' || c == '\r'; }),
                        paste.end());
            if (m_replace)
            {
                text.clear();
                cursor = 0;
                m_replace = false;
            }
            text.insert(cursor, paste);
            cursor += paste.size();
        }
    }
    else if (key == TZW_KEY_ENTER || key == TZW_KEY_KP_ENTER || key == TZW_KEY_ESCAPE || key == TZW_KEY_TAB)
    {
        GUIWindowMgr::shared()->focusText(nullptr, key != TZW_KEY_ESCAPE);
        return true;
    }
    else if (key == TZW_KEY_BACKSPACE || key == TZW_KEY_DELETE)
    {
        if (m_replace)
        {
            text.clear();
            cursor = 0;
        }
        else if (key == TZW_KEY_BACKSPACE)
        {
            auto prev = previousChar(text, cursor);
            text.erase(prev, cursor - prev);
            cursor = prev;
        }
        else
            text.erase(cursor, nextChar(text, cursor) - cursor);
        m_replace = false;
    }
    else if (key == TZW_KEY_HOME || key == TZW_KEY_END || key == TZW_KEY_LEFT || key == TZW_KEY_RIGHT)
    {
        m_replace = false;
        if (key == TZW_KEY_HOME)
            cursor = 0;
        if (key == TZW_KEY_END)
            cursor = text.size();
        if (key == TZW_KEY_LEFT)
            cursor = previousChar(text, cursor);
        if (key == TZW_KEY_RIGHT)
            cursor = nextChar(text, cursor);
    }
    display();
    return true;
}
bool GUITextInput::onCharInput(unsigned int c)
{
    if (!m_editing || !isEnable())
        return false;
    if (c < 32 || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff))
        return true;
    std::string utf8;
    if (c < 128)
        utf8.push_back(static_cast<char>(c));
    else
    {
        int tails = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
        utf8.push_back(static_cast<char>((0xff << (7 - tails)) | (c >> (6 * tails))));
        while (tails--)
            utf8.push_back(static_cast<char>(0x80 | ((c >> (6 * tails)) & 63)));
    }
    if (m_replace)
    {
        m_draft.clear();
        m_cursor = 0;
        m_replace = false;
    }
    m_draft.insert(m_cursor, utf8);
    m_cursor += utf8.size();
    display();
    return true;
}
}
