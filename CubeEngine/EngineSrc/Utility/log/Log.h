#ifndef TZW_LOG_H
#define TZW_LOG_H
#include <cstdio>
namespace tzw
{
	void tlog(const char * pattern, ...);
	void tlogError(const char * pattern, ...);
	std::FILE* openLogFile(const char* name);
	void initLogSystem();
}
#endif // !TZW_LOG_H
