#include "Log.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "Game/ConsolePanel.h"
#include "Engine/Engine.h"
#include <ctime>

namespace tzw
{
	static FILE * fileHandle;
	std::FILE* openLogFile(const char* name)
	{
		const std::filesystem::path dir = Engine::shared()->getRootDir() / "Logs";
		std::error_code error;
		std::filesystem::create_directories(dir, error);
		std::FILE* file = nullptr;
		if (error || _wfopen_s(&file, (dir / name).c_str(), L"w") != 0)
			std::fprintf(stderr, "Cannot open log %s\n", (dir / name).u8string().c_str());
		return file;
	}

	void initLogSystem()
	{
		fileHandle = openLogFile("log.txt");
	}

	void tlog(const char * pattern, ...)
	{
		const int MAX_BUFFER_SIZE = 128;
		static char header[MAX_BUFFER_SIZE];

		time_t t = time(NULL);
		struct tm *lt = localtime(&t);
		static char thePattern[512] = {};
		snprintf(header, MAX_BUFFER_SIZE, "[%02d/%02d/%02d %02d:%02d:%02d] ", lt->tm_mon+1, lt->tm_mday, lt->tm_year%100, lt->tm_hour, lt->tm_min, lt->tm_sec);
		memset(thePattern,0,512);
		
		memcpy(thePattern,header,strlen(header));
		strcat(thePattern,pattern);
		strcat(thePattern, "\n");
		va_list vaArg;
		va_start(vaArg,pattern);
		va_list stdoutArg;
		va_copy(stdoutArg, vaArg);
		vfprintf(stdout,thePattern, stdoutArg);
		va_end(stdoutArg);
		if (fileHandle)
		{
			va_list fileArg;
			va_copy(fileArg, vaArg);
			vfprintf(fileHandle, thePattern, fileArg);
			fflush(fileHandle);
			va_end(fileArg);
		}
		auto consolePanel = ConsolePanel::shared();
		if(consolePanel)
		{
			va_list consoleArg;
			va_copy(consoleArg, vaArg);
			consolePanel->AddLog(pattern, consoleArg);
			va_end(consoleArg);
		}
		va_end(vaArg);
	}

	void tlogError(const char * pattern, ...)
	{
		const int MAX_BUFFER_SIZE = 128;
		static char header[MAX_BUFFER_SIZE];

		time_t t = time(NULL);
		struct tm *lt = localtime(&t);
		static char thePattern[2048] = {};
		snprintf(header, MAX_BUFFER_SIZE, "[%02d/%02d/%02d %02d:%02d:%02d][error]", lt->tm_mon+1, lt->tm_mday, lt->tm_year%100, lt->tm_hour, lt->tm_min, lt->tm_sec);
		memset(thePattern,0,2048);
		
		memcpy(thePattern,header,strlen(header));
		strcat(thePattern,pattern);
		strcat(thePattern, "\n");
		va_list vaArg;
		va_start(vaArg,pattern);
		va_list stdoutArg;
		va_copy(stdoutArg, vaArg);
		vfprintf(stdout,thePattern, stdoutArg);
		va_end(stdoutArg);
		if (fileHandle)
		{
			va_list fileArg;
			va_copy(fileArg, vaArg);
			vfprintf(fileHandle, thePattern, fileArg);
			fflush(fileHandle);
			va_end(fileArg);
		}
		auto consolePanel = ConsolePanel::shared();
		if(consolePanel)
		{
			va_list consoleArg;
			va_copy(consoleArg, vaArg);
			consolePanel->AddLog(thePattern, consoleArg);
			va_end(consoleArg);
		}
		va_end(vaArg);
	}

}

