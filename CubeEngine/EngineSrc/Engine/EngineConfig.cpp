#include "EngineConfig.h"
#include "Utility/log/Log.h"
#include "rapidjson/document.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"
#include <filesystem>
#include <fstream>
#include <sstream>

namespace tzw
{
namespace
{
bool readConfig(const std::filesystem::path& filePath, rapidjson::Document& doc)
{
    std::ifstream file(filePath, std::ios::binary);
    if (!file)
    {
        tlogError("Cannot open %s", filePath.u8string().c_str());
        return false;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    const std::string text = buffer.str();
    doc.Parse(text.c_str(), text.size());
    if (doc.HasParseError() || !doc.IsObject())
    {
        tlogError("Invalid %s at offset %zu", filePath.u8string().c_str(), doc.GetErrorOffset());
        return false;
    }
    if (!doc.HasMember("Engine") || doc["Engine"] != "CubeEngine")
    {
        tlogError("Expected Engine = CubeEngine in %s", filePath.u8string().c_str());
        return false;
    }
    for (const char* name : {"Window", "Rendering", "Asset", "Debug", "Localization"})
    {
        if (!doc.HasMember(name) || !doc[name].IsObject())
        {
            tlogError("Expected an object for %s in %s", name, filePath.u8string().c_str());
            return false;
        }
    }
    return true;
}

bool readSearchPaths(const rapidjson::Value& asset, std::vector<AssetSearchPath>& paths)
{
    if (!asset.HasMember("SearchPaths") || !asset["SearchPaths"].IsArray() || asset["SearchPaths"].Empty())
    {
        tlogError("Expected a non-empty array for Asset.SearchPaths in %s", EngineConfig::FILE_NAME);
        return false;
    }
    for (const rapidjson::Value& entry : asset["SearchPaths"].GetArray())
    {
        if (!entry.IsObject() || !entry.HasMember("Path") || !entry["Path"].IsString() ||
            !entry.HasMember("Type") || !entry["Type"].IsString())
        {
            tlogError("Expected Path and Type strings for Asset.SearchPaths[%zu] in %s", paths.size(), EngineConfig::FILE_NAME);
            return false;
        }

        AssetSearchPath path;
        path.m_path = entry["Path"].GetString();
        if (path.m_path.size() != entry["Path"].GetStringLength() ||
            path.m_path.find_first_not_of(" \t\r\n") == std::string::npos)
        {
            tlogError("Invalid Asset.SearchPaths[%zu].Path in %s", paths.size(), EngineConfig::FILE_NAME);
            return false;
        }
        if (entry["Type"] == "discrete")
            path.m_type = AssetPathType::Discrete;
        else if (entry["Type"] == "package")
            path.m_type = AssetPathType::Package;
        else
        {
            tlogError("Expected discrete or package for Asset.SearchPaths[%zu].Type in %s", paths.size(), EngineConfig::FILE_NAME);
            return false;
        }
        paths.push_back(path);
    }
    return true;
}

bool readBool(const rapidjson::Value& group, const char* name, bool defaultValue)
{
    if (!group.HasMember(name))
        return defaultValue;
    if (group[name].IsBool())
        return group[name].GetBool();

    tlogError("Expected a boolean for %s in %s, using default", name, EngineConfig::FILE_NAME);
    return defaultValue;
}

rapidjson::Value& getOption(rapidjson::Document& doc, const char* groupName, const char* name)
{
    rapidjson::Value& group = doc[groupName];
    if (!group.HasMember(name))
        group.AddMember(rapidjson::StringRef(name), rapidjson::Value(), doc.GetAllocator());
    return group[name];
}
}

bool EngineConfig::unserialize(const std::filesystem::path& rootDir)
{
    rapidjson::Document doc;
    if (!readConfig(rootDir / FILE_NAME, doc))
        return false;

    EngineConfig config;
    if (!readSearchPaths(doc["Asset"], config.m_searchPaths))
        return false;

    const rapidjson::Value& window = doc["Window"];
    if (window.HasMember("Width") && window["Width"].IsInt() && window["Width"].GetInt() > 0)
        config.m_width = window["Width"].GetInt();
    if (window.HasMember("Height") && window["Height"].IsInt() && window["Height"].GetInt() > 0)
        config.m_height = window["Height"].GetInt();
    if (readBool(window, "BorderlessFullscreen", false))
        config.m_windowMode = WindowMode::Borderless;
    else if (readBool(window, "IsFullScreen", false))
        config.m_windowMode = WindowMode::Fullscreen;

    const rapidjson::Value& rendering = doc["Rendering"];
    RenderSettings& settings = config.m_renderSettings;
    settings.setRenderThreadEnabled(readBool(rendering, "RenderThreadEnable", settings.renderThreadEnabled()));
    settings.setShadowsEnabled(readBool(rendering, "ShadowEnable", settings.shadowsEnabled()));
    settings.setAAEnabled(readBool(rendering, "AAEnable", settings.aaEnabled()));
    settings.setBloomEnabled(readBool(rendering, "BloomEnable", settings.bloomEnabled()));
    settings.setFogEnabled(readBool(rendering, "FogEnable", settings.fogEnabled()));
    settings.setSSREnabled(readBool(rendering, "SSREnable", settings.ssrEnabled()));
    settings.setSSGIEnabled(readBool(rendering, "SSGIEnable", settings.ssgiEnabled()));

    config.m_isGraphicsDebugCheck = readBool(doc["Debug"], "IsGraphicsDebugCheck", false);
    config.m_shaderDebug.enabled = readBool(doc["Debug"], "ShaderDebugInfo", false);
    config.m_shaderDebug.disableOptimization = readBool(doc["Debug"], "DisableShaderOptimization", false);
    const rapidjson::Value& localization = doc["Localization"];
    if (localization.HasMember("Language") && localization["Language"].IsString() &&
        localization["Language"].GetStringLength() > 0)
        config.m_language = localization["Language"].GetString();

    *this = config;
    return true;
}

bool EngineConfig::serializeOptions(const std::filesystem::path& rootDir) const
{
    // Preserve edits to search paths and other settings made while the client was running.
    rapidjson::Document doc;
    const std::filesystem::path filePath = rootDir / FILE_NAME;
    if (!readConfig(filePath, doc))
        return false;

    getOption(doc, "Window", "Width").SetInt(m_width);
    getOption(doc, "Window", "Height").SetInt(m_height);
    getOption(doc, "Window", "IsFullScreen").SetBool(m_windowMode != WindowMode::Windowed);
    getOption(doc, "Window", "BorderlessFullscreen").SetBool(m_windowMode == WindowMode::Borderless);
    getOption(doc, "Rendering", "RenderThreadEnable").SetBool(m_renderSettings.renderThreadEnabled());
    getOption(doc, "Rendering", "ShadowEnable").SetBool(m_renderSettings.shadowsEnabled());
    getOption(doc, "Rendering", "AAEnable").SetBool(m_renderSettings.aaEnabled());
    getOption(doc, "Rendering", "BloomEnable").SetBool(m_renderSettings.bloomEnabled());
    getOption(doc, "Rendering", "FogEnable").SetBool(m_renderSettings.fogEnabled());
    getOption(doc, "Rendering", "SSREnable").SetBool(m_renderSettings.ssrEnabled());
    getOption(doc, "Rendering", "SSGIEnable").SetBool(m_renderSettings.ssgiEnabled());
    getOption(doc, "Localization", "Language").SetString(m_language, doc.GetAllocator());

    rapidjson::StringBuffer buffer;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
    writer.SetIndent('\t', 1);
    if (!doc.Accept(writer))
    {
        tlogError("Cannot serialize %s", filePath.u8string().c_str());
        return false;
    }

    std::filesystem::path tempPath = filePath;
    tempPath += ".tmp";
    std::ofstream file(tempPath);
    file << buffer.GetString() << '\n';
    file.close();
    std::error_code error;
    if (file)
        std::filesystem::rename(tempPath, filePath, error);
    if (!file || error)
    {
        tlogError("Cannot save %s via %s", filePath.u8string().c_str(), tempPath.u8string().c_str());
        std::filesystem::remove(tempPath, error);
        return false;
    }
    return true;
}
}
