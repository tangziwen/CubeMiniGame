#include "Engine/Engine.h"
#include "Base/TranslationMgr.h"
#include "Engine/EngineConfig.h"
#include "Utility/file/Tfile.h"
#include "Utility/log/Log.h"
#include "zip/zip.h"
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace tzw;

namespace
{
bool writeEntry(zip_t* package, const char* name, const char* text)
{
    return zip_entry_open(package, name) == 0 &&
           zip_entry_write(package, text, std::strlen(text)) == 0 &&
           zip_entry_close(package) == 0;
}

bool createPackage(const char* path, const char* text)
{
    zip_t* package = zip_open(path, 0, 'w');
    if (!package)
        return false;
    bool ok = writeEntry(package, "shared.txt", text) &&
              writeEntry(package, "packed.txt", text) &&
              writeEntry(package, "empty-local.txt", text) &&
              writeEntry(package, "empty-packed.txt", "") &&
              writeEntry(package, "Texture/cooked.dds", text) &&
              writeEntry(package, "Texture/raw.jpg", text) &&
              writeEntry(package, "UITexture/icon.png", text);
    zip_close(package);
    return ok;
}

bool checkConfig()
{
    Tfile* files = Tfile::shared();
    const fs::path root = fs::current_path();
    fs::create_directories("local/Texture");
    std::ofstream("local/Texture/loose.dds") << "loose";
    fs::create_directories(L"外部 assets/Texture");
    std::ofstream("root.txt") << "root";
    std::ofstream("local/EngineConfig.json") << "wrong config";
    std::ofstream("local/shared.txt") << "local";
    std::ofstream("local/empty-local.txt") << "";
    std::ofstream("local/empty-packed.txt") << "local";
    std::ofstream(fs::path(L"外部 assets/shared.txt")) << "external";
    std::ofstream(fs::path(L"外部 assets/only.txt")) << "only";
    std::ofstream(fs::path(L"外部 assets/packed.txt")) << "external";
    std::ofstream(fs::path(L"外部 assets/Texture/original.png")) << "original";
    std::ofstream(fs::path(L"外部 assets/Texture/cooked.png")) << "uncooked";
    if (!createPackage("z.pkg", "first") || !createPackage("a.pkg", "second"))
        return false;

    std::ofstream("EngineConfig.json") << R"({
        "Engine":"CubeEngine","Window":{"Width":1280,"Height":720,"IsFullScreen":true,"BorderlessFullscreen":true},
        "Rendering":{"RenderThreadEnable":false,"ShadowEnable":false,"AAEnable":false,"SkyEnable":true,"GIMethod":"SDFGI","GIEnable":true,
                     "OcclusionCullingEnable":false,
                     "SDFGI":{"HorizontalRange":33,"VerticalRange":17,"VoxelsPerMeter":3,"MaxRaySteps":61,
                              "RaysPerPixel":2,"MaxRayDistance":42,"HistoryWeight":0.75,"NormalBias":1.25,
                              "EdgeFadeDistance":2,"Intensity":1.5,"Future":17}},
        "Asset":{"SearchPaths":[
            {"Path":"local","Type":"discrete"},
            {"Path":"z.pkg","Type":"package"},
            {"Path":"外部 assets/","Type":"discrete"},
            {"Path":"a.pkg","Type":"package"}
        ]},
        "Debug":{"IsGraphicsDebugCheck":true,"ShaderDebugInfo":true,"DisableShaderOptimization":true},
        "Localization":{"Language":"English"},
        "Future":{"Keep":42}
    })";
    Engine* engine = Engine::shared();
    fs::current_path(root / "local");
    if (!Engine::preSetting(root) || engine->getRootDir() != root ||
        engine->getSavedDataDir() != root / "SavedData" || fs::current_path() != root / "local" ||
        engine->windowMode() != WindowMode::Borderless ||
        engine->configuredWindowSize().x != 1280 || engine->configuredWindowSize().y != 720)
        return false;
    if (!files->isExist("Texture/loose.tga") || !files->isExist("Texture/raw.jpg") ||
        files->getData((root / "root.txt").u8string(), true).getString() != "root")
        return false;
    Data loose = files->getData("Texture/loose.tga", true);
    Data raw = files->getData("Texture/raw.jpg", true);
    if (!loose.mangledForDDS || loose.getString() != "loose" || raw.mangledForDDS || raw.getString() != "first")
        return false;
    if (files->isExist("root.txt") || !files->isExist("shared.txt") ||
        files->getData("shared.txt", true).getString() != "local" ||
        !files->isExist("empty-local.txt") || !files->getData("empty-local.txt", true).getString().empty() ||
        !files->isExist("only.txt") || files->getData("only.txt", true).getString() != "only" ||
        !files->isExist("packed.txt") || files->getData("packed.txt", true).getString() != "first")
        return false;
    if (!files->isExist("Texture/original.png") || !files->isExist("Texture/cooked.png") ||
        !files->isExist("UITexture/icon.png"))
        return false;
    Data original = files->getData("Texture/original.png", true);
    Data cooked = files->getData("Texture/cooked.png", true);
    Data icon = files->getData("UITexture/icon.png", true);
    if (original.mangledForDDS || original.getString() != "original" ||
        !cooked.mangledForDDS || cooked.getString() != "first" ||
        icon.mangledForDDS || icon.getString() != "first")
        return false;

    if (TR(u8"创建世界") != u8"创建世界" || std::strcmp(TRC("Menu"), "Menu") != 0)
        return false;
    for (const char* name : {"log.txt", "vulkanLog.txt"})
    {
        std::FILE* file = openLogFile(name);
        if (!file || std::fclose(file) != 0 || !fs::is_regular_file(root / "Logs" / name) ||
            fs::exists(root / name) || fs::exists(name))
            return false;
    }
    engine->saveConfig();
    if (fs::current_path() != root / "local" || std::ifstream("EngineConfig.json").peek() != 'w')
        return false;
    fs::current_path(root);
    EngineConfig saved;
    if (!saved.unserialize(root) || !saved.m_isGraphicsDebugCheck ||
        !saved.m_shaderDebug.enabled || !saved.m_shaderDebug.disableOptimization ||
        !saved.m_renderSettings.sdfgiEnabled() || saved.m_renderSettings.ssgiEnabled() ||
        saved.m_renderSettings.renderThreadEnabled() || saved.m_renderSettings.occlusionCullingEnabled() ||
        saved.m_renderSettings.shadowsEnabled() || saved.m_renderSettings.aaEnabled() ||
        saved.m_searchPaths.size() != 4 ||
        saved.m_searchPaths[0].m_path != "local" || saved.m_searchPaths[0].m_type != AssetPathType::Discrete ||
        saved.m_searchPaths[1].m_path != "z.pkg" || saved.m_searchPaths[1].m_type != AssetPathType::Package ||
        saved.m_searchPaths[2].m_path != "外部 assets/" || saved.m_searchPaths[2].m_type != AssetPathType::Discrete ||
        saved.m_searchPaths[3].m_path != "a.pkg" || saved.m_searchPaths[3].m_type != AssetPathType::Package)
        return false;
    std::ifstream file("EngineConfig.json");
    std::string text;
    std::getline(file, text, '\0');
    file.close();
    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError() || !doc.HasMember("Localization") || doc["Localization"]["Language"] != "English" ||
        !doc.HasMember("Future") || doc["Future"]["Keep"].GetInt() != 42 ||
        !doc["Rendering"]["SkyEnable"].GetBool() || doc["Rendering"]["GIMethod"] != "SDFGI" ||
        !doc["Rendering"]["GIEnable"].GetBool())
        return false;
    const auto& gi = saved.m_renderSettings.sdfgi();
    const auto grid = gi.volume.gridSize();
    if (grid.width != 99 || grid.height != 51 || grid.cellSize != 1.f / 3 ||
        gi.maxRaySteps != 61 || gi.raysPerPixel != 2 || gi.maxRayDistance != 42 ||
        gi.historyWeight != 0.75f || gi.normalBias != 1.25f || gi.edgeFadeDistance != 2 ||
        gi.intensity != 1.5f || doc["Rendering"]["SDFGI"]["Future"].GetInt() != 17)
        return false;
    saved.m_renderSettings.sdfgi().volume.voxelsPerMeter = 16;
    saved.m_renderSettings.sdfgi().historyWeight = 0.99f;
    saved.m_renderSettings.setGIMethod(GIMethod::SSGI);
    saved.m_renderSettings.setOcclusionCullingEnabled(true);
    if (!saved.serializeOptions(root) || !saved.unserialize(root) ||
        !saved.m_renderSettings.occlusionCullingEnabled() ||
        !saved.m_renderSettings.ssgiEnabled() || saved.m_renderSettings.sdfgiEnabled() ||
        saved.m_renderSettings.sdfgi().volume.gridSize().width != 256 ||
        saved.m_renderSettings.sdfgi().historyWeight != 0.99f)
        return false;
    if (SDFGIVolumeSettings{4.f, 4.f, 0.25f}.gridSize().width < 2) return false;
    saved.m_renderSettings.setGIEnabled(false);
    if (saved.m_renderSettings.ssgiEnabled() || saved.m_renderSettings.sdfgiEnabled())
        return false;

    std::ofstream("EngineConfig.json") << R"({
        "Engine":"CubeEngine","Window":{},"Rendering":{},"Debug":{},
        "Asset":{"SearchPaths":[
            {"Path":"missing.pkg","Type":"package"},
            {"Path":"a.pkg","Type":"package"},
            {"Path":"local","Type":"discrete"},
            {"Path":"z.pkg","Type":"package"},
            {"Path":"./","Type":"discrete"}
        ]}
    })";
    if (!saved.unserialize(root) || !saved.m_renderSettings.renderThreadEnabled() || saved.m_shaderDebug.enabled || saved.m_shaderDebug.disableOptimization)
        return false;
    if (!engine->loadConfig() || !files->isExist("root.txt") || files->isExist("only.txt") ||
        !files->isExist("empty-packed.txt") || !files->getData("empty-packed.txt", true).getString().empty() ||
        files->getData("shared.txt", true).getString() != "second")
        return false;

    for (const char* entry : {R"("local")", R"({"Path":"local"})", R"({"Path":" ","Type":"discrete"})",
                              R"({"Path":"local","Type":"unknown"})"})
    {
        std::ofstream("EngineConfig.json") << R"({"Engine":"CubeEngine","Window":{},"Rendering":{},"Debug":{},"Localization":{},
            "Asset":{"SearchPaths":[)" << entry << "]}}";
        if (engine->loadConfig() || files->getData("shared.txt", true).getString() != "second")
            return false;
    }
    std::ofstream("EngineConfig.json") << R"({"Engine":"Other","Window":{},"Rendering":{},"Debug":{},
        "Localization":{},"Asset":{"SearchPaths":[{"Path":"local","Type":"discrete"}]}})";
    if (engine->loadConfig() || engine->loadConfig(root / "missing") || engine->getRootDir() != root)
        return false;
    std::ofstream("EngineConfig.json") << "invalid";
    return !saved.serializeOptions(root) && std::ifstream("EngineConfig.json").peek() == 'i';
}
}

int main(int argc, char** argv)
try
{
    Tfile* files = Tfile::shared();
    if (argc > 1)
    {
        const fs::path cwd = fs::current_path();
        if (!Engine::preSetting() || fs::current_path() != cwd)
            return 1;
        for (int i = 1; i < argc; ++i)
        {
            if (!files->isExist(argv[i]) || files->getData(argv[i], false).isNull())
            {
                std::cerr << "Failed to read " << argv[i] << '\n';
                return 1;
            }
        }
        return 0;
    }

    const fs::path previous = fs::current_path();
    const std::string id = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const fs::path root = fs::temp_directory_path() / ("CubeAssets-" + id);
    if (!fs::create_directory(root))
        return 1;
    fs::current_path(root);
    bool ok = checkConfig();
    files->clearSearchPaths();
    fs::current_path(previous);
    fs::remove_all(root);
    if (!ok)
        std::cerr << "Config or asset lookup test failed\n";
    return ok ? 0 : 1;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
