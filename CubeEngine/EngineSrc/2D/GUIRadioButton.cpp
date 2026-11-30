#include "GUIRadioButton.h"

namespace tzw
{
GUIRadioButton* GUIRadioButton::create(std::string text)
{
    auto* radio = new GUIRadioButton();
    radio->initIndicator(std::move(text), GUIShape::Kind::Circle);
    return radio;
}
void GUIRadioButton::activate()
{
    if (!isChecked())
        notifyChecked(true);
}
}
