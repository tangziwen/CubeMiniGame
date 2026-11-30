#pragma once
#include "GUITextInput.h"
namespace tzw
{
template <class T> class GUINumericInput : public GUITextInput
{
  public:
    static GUINumericInput* create();
    void bind(std::string caption, T value, std::function<void(T)> commit);
    T value() const
    {
        return m_number;
    }

  private:
    bool normalizeValue(std::string& value) override;
    T m_number{};
};
using GUIIntegerInput = GUINumericInput<int>;
using GUINumberInput = GUINumericInput<float>;
}
