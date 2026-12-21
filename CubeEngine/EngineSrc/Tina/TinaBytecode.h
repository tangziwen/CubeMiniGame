#pragma once
#include "TinaCompiler.h"

#include <iosfwd>
#include <string_view>

namespace tzw
{
bool isTinaBytecode(std::string_view bytes);
void serializeTinaProgram(const TinaProgram& program, std::ostream& output);
TinaProgram unserializeTinaProgram(std::string_view bytes);
}
