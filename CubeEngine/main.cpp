#include "EngineSrc/Engine/Engine.h"
#include "Application/GameEntry.h"
#include "Application/CornellBoxEntry.h"
#include "Application/HiZBenchmarkEntry.h"
#include <charconv>
#include <rapidjson/rapidjson.h>
#include <iostream>
#include <cstring>
#include <time.h>
#include <windows.h>
#include <DbgHelp.h>
#include "Math/vec3.h"
#include "Base/BlackBoard.h"

#pragma comment(lib, "dbghelp.lib")

using namespace std;
using namespace tzw;
#if _MSC_VER >= 1900
FILE _iob[] = { *stdin, *stdout, *stderr };

extern "C" FILE * __cdecl __iob_func()
{
	return _iob;
}
#endif

//Nvidia
extern "C" 
{
  __declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
}
//AMD
extern "C"
{
  __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

#pragma comment(linker, "/subsystem:console")

#define macro_test(A,B,C) printf("hehehe" #A #B #C );




int main(int argc, char *argv[]) 
{
    bool enableEditor = false;
    bool cornellBox = false;
    bool hiZBenchmark = false;
    unsigned seed = 20261222;
    std::filesystem::path captureDir;
    std::filesystem::path rootDir;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--editor") == 0)
            enableEditor = true;
        else if (std::strcmp(argv[i], "--cornell-box") == 0)
            cornellBox = true;
        else if (std::strcmp(argv[i], "--hiz-benchmark") == 0)
            hiZBenchmark = true;
        else if (std::strcmp(argv[i], "--hiz-seed") == 0)
        {
            if (++i == argc) return 1;
            const char* end = argv[i] + std::strlen(argv[i]);
            const auto parsed = std::from_chars(argv[i], end, seed);
            if (parsed.ec != std::errc{} || parsed.ptr != end)
            {
                std::cerr << "Expected an unsigned integer after --hiz-seed\n";
                return 1;
            }
        }
        else if (std::strcmp(argv[i], "--capture-dir") == 0)
        {
            if (++i == argc || !argv[i][0]) return 1;
            captureDir = std::filesystem::absolute(argv[i]);
        }
        else if (std::strcmp(argv[i], "--root-dir") == 0)
        {
            if (++i == argc || !argv[i][0])
            {
                std::cerr << "Expected a directory after --root-dir\n";
                return 1;
            }
            rootDir = argv[i];
        }
    }
    if (!Engine::preSetting(rootDir))
        return 1;
    if (hiZBenchmark)
        return Engine::run(argc, argv, new HiZBenchmarkEntry(seed, captureDir));
    if (cornellBox)
        return Engine::run(argc, argv, new CornellBoxEntry(captureDir));
    return Engine::run(argc, argv, new GameEntry(enableEditor));
}
