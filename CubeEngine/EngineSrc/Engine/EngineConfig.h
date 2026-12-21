#pragma once

#include "EngineDef.h"
#include "Shader/ShaderSource.h"
#include "Rendering/RenderSettings.h"
#include <filesystem>
#include <string>
#include <vector>

namespace tzw
{
enum class AssetPathType
{
    Discrete,
    Package
};

struct AssetSearchPath
{
    std::string m_path;
    AssetPathType m_type = AssetPathType::Discrete;
};

struct EngineConfig
{
    static constexpr const char* FILE_NAME = "EngineConfig.json";
    bool unserialize(const std::filesystem::path& rootDir);
    bool serializeOptions(const std::filesystem::path& rootDir) const;

    int m_width = 1024;
    int m_height = 768;
    WindowMode m_windowMode = WindowMode::Windowed;
    RenderSettings m_renderSettings;
    std::vector<AssetSearchPath> m_searchPaths;
    bool m_isGraphicsDebugCheck = false;
    ShaderDebugOptions m_shaderDebug;
    std::string m_language = "Chinese";
};
}
