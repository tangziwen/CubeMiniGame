
#pragma once
#include "TinaCompiler.h"
#include <functional>

namespace tzw
{
using TinaBindings = std::unordered_map<std::string, TinaVal>;

class TinaExecutionState
{
public:
    size_t getStackPointer() const { return m_sp; }

private:
    friend class TinaRunTime;
    size_t m_sp = 0;
};

class TinaRunTime
{
public:
    using Output = std::function<void(const std::string&)>;

    explicit TinaRunTime(Output output = {});
    TinaVal execute(const TinaProgram* program, const std::string& functionName = {},
                    const TinaBindings& inputs = {}, TinaExecutionState* state = nullptr) const;

private:
    using Globals = std::unordered_map<std::string, TinaSlot>;
    TinaVal run(const TinaProgram& program, size_t functionIndex, Globals& globals,
                TinaExecutionState* state) const;

    Output m_output;
};
}
