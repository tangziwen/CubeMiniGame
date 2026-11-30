#include "GUINumericInput.h"
#include <charconv>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <type_traits>
namespace tzw
{
namespace
{
std::string formatNumber(int value)
{
    return std::to_string(value);
}
std::string formatNumber(float value)
{
    char out[64];
    auto result = std::to_chars(out, out + sizeof(out), value);
    return {out, result.ptr};
}
}
template <class T> GUINumericInput<T>* GUINumericInput<T>::create()
{
    auto* input = new GUINumericInput();
    input->initInput();
    return input;
}
template <class T> void GUINumericInput<T>::bind(std::string caption, T value, std::function<void(T)> commit)
{
    m_number = value;
    GUITextInput::bind(std::move(caption), formatNumber(value),
                       [this, commit = std::move(commit)](const std::string&)
                       {
                           if (commit)
                               commit(m_number);
                       });
}
template <class T> bool GUINumericInput<T>::normalizeValue(std::string& text)
{
    T parsed{};
    if constexpr (std::is_same_v<T, int>)
    {
        auto end = text.data() + text.size();
        auto result = std::from_chars(text.data(), end, parsed);
        if (result.ec != std::errc() || result.ptr != end)
            return false;
    }
    else
    {
        char* end = nullptr;
        errno = 0;
        parsed = std::strtof(text.c_str(), &end);
        if (end == text.c_str() || end != text.data() + text.size() || errno == ERANGE || !std::isfinite(parsed))
            return false;
    }
    m_number = parsed;
    text = formatNumber(parsed);
    return true;
}
template class GUINumericInput<int>;
template class GUINumericInput<float>;
}
