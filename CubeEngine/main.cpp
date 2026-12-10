#include "EngineSrc/Engine/Engine.h"
#include "Application/GameEntry.h"
#include <rapidjson/rapidjson.h>
#include <iostream>
#include <string_view>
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
    Engine::preSetting();
	std::vector<void * > test_list = {};
	printf("%d",  test_list.size());

    bool enableEditor = false;
    for (int i = 1; i < argc; ++i)
        if (std::string_view(argv[i]) == "--editor") enableEditor = true;
    return Engine::run(argc, argv, new GameEntry(enableEditor));
}
