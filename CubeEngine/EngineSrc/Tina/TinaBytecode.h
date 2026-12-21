#pragma once
#include "TinaCompiler.h"

#include <iosfwd>
#include <string>

namespace tzw
{
bool isTinaBytecode(const std::string& bytes);
void serializeTinaProgram(const TinaProgram& program, std::ostream& output);
TinaProgram unserializeTinaProgram(const std::string& bytes);
}
