#pragma once
#include <string>
#include <vector>

namespace tzw
{
using ShaderDefines = std::vector<std::string>;

struct ShaderDebugOptions
{
    bool enabled = false;
    bool disableOptimization = false;
};

struct ShaderSource
{
    std::string path;
    std::string entry;

    bool operator==(const ShaderSource& other) const
    {
        return path == other.path && entry == other.entry;
    }
};
}
