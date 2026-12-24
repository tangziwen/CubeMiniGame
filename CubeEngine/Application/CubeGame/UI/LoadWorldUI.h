#pragma once
#include "2D/GUITitledFrame.h"
#include <filesystem>
namespace tzw
{
class LoadWorldUI
{
  public:
    void prepare();
    void fields(GUIWindow& fields);
    std::function<void(std::string, std::filesystem::path)> m_onCreate;

  private:
    struct Entry
    {
        std::string name;
        std::filesystem::path path;
        std::string label;
    };
    std::vector<Entry> m_worlds;
};
}
