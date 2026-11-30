#pragma once
#include "GUICheckBox.h"

namespace tzw
{
class GUIRadioButton : public GUICheckBox
{
  public:
    static GUIRadioButton* create(std::string text = {});

  protected:
    void activate() override;
};
}
