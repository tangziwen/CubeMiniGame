
#include "TinaRunTime.h"

#include <iostream>

namespace tzw
{
namespace
{
constexpr size_t MAX_CALL_DEPTH = 256;

struct FunctionEntryInfo
{
    size_t m_functionIndex;
    size_t m_returnAddr;
    size_t m_returnRegister;
    size_t m_stackBase;
    size_t m_registerBase;
    TinaSourceLocation m_callLocation;
};

TinaSlot& elementAt(const TinaVal& array, const TinaVal& subscript, TinaSourceLocation location)
{
    if (array.m_type != TinaValType::ARRAY || !array.m_array)
        throw TinaError(location, "subscript requires an array");
    if (subscript.m_type != TinaValType::INT)
        throw TinaError(location, "array index must be an integer");

    const auto index = subscript.m_data.m_valI;
    auto& elements = array.m_array->m_elements;
    if (index < 0 || static_cast<uint64_t>(index) >= elements.size())
        throw TinaError(location, "array index " + std::to_string(index) + " is out of bounds");
    return elements[static_cast<size_t>(index)];
}

std::shared_ptr<TinaVal> resolveReference(const TinaVal& reference, TinaSourceLocation location)
{
    if (reference.m_type != TinaValType::REF)
        throw TinaError(location, "dereference requires a reference");
    auto value = reference.m_reference.lock();
    if (!value)
        throw TinaError(location, "cannot dereference an expired reference");
    return value;
}
}

TinaRunTime::TinaRunTime(Output output) : m_output(std::move(output))
{
    if (!m_output)
        m_output = [](const std::string& text) { std::cout << text << '\n'; };
}

TinaVal TinaRunTime::execute(const TinaProgram* program, const std::string& functionName,
                            const TinaBindings& inputs, TinaExecutionState* state) const
{
    if (!program || program->m_functions.empty())
        throw TinaError({}, "missing Tina program");

    Globals globals;
    for (const auto& entry : inputs)
        globals.try_emplace(entry.first, entry.second);
    for (const auto& entry : program->m_entries)
        globals.try_emplace(entry.first, TinaVal::makeFunction(entry.second));

    auto entry = program->m_entries.end();
    if (!functionName.empty())
    {
        entry = program->m_entries.find(functionName);
        if (entry == program->m_entries.end())
            throw TinaError({}, "unknown entry function '" + functionName + "'");
    }
    else if (!program->m_hasTopLevelStatements)
        entry = program->m_entries.find("main");

    auto result = run(*program, 0, globals, state);
    if (entry != program->m_entries.end())
        return run(*program, entry->second, globals, state);
    return result;
}

TinaVal TinaRunTime::run(const TinaProgram& program, size_t functionIndex, Globals& globals,
                        TinaExecutionState* state) const
{
    size_t pc = 0;
    size_t sp = 0;
    if (state)
        state->m_sp = sp;
    std::vector<TinaVal> registers;
    std::vector<TinaSlot> stack;
    std::vector<FunctionEntryInfo> funcAddrStack;

    const auto setStackPointer = [&](uint64_t value, TinaSourceLocation location)
    {
        if (value > stack.max_size())
            throw TinaError(location, "Tina data stack is too large");
        stack.resize(static_cast<size_t>(value));
        sp = static_cast<size_t>(value);
        if (state)
            state->m_sp = sp;
    };

    const auto pushFrame = [&](size_t callee, size_t argsStart, size_t argCount,
                               size_t returnRegister, TinaSourceLocation location)
    {
        const auto& function = program.m_functions.at(callee);
        if (argCount > sp)
            throw TinaError(location, "missing Tina argument stack slots");
        const auto stackBase = sp - argCount;
        const auto registerBase = registers.size();
        funcAddrStack.push_back({callee, pc, returnRegister, stackBase, registerBase, location});
        if (funcAddrStack.size() > MAX_CALL_DEPTH)
            throw TinaError(location, "maximum Tina call depth exceeded");
        if (argCount != function.m_argCount)
            throw TinaError(location, "'" + function.m_name + "' expects " + std::to_string(function.m_argCount) +
                            " arguments, got " + std::to_string(argCount));

        registers.resize(registerBase + function.m_registerCount);
        for (size_t index = 0; index < argCount; ++index)
            stack[stackBase + index].value() = registers[argsStart + index];
        pc = function.m_entryAddr;
    };

    const auto globalSlot = [&](size_t address, TinaSourceLocation location) -> TinaSlot&
    {
        const auto& name = program.m_strLiteral[address];
        const auto value = globals.find(name);
        if (value == globals.end())
            throw TinaError(location, "global '" + name + "' has no value");
        return value->second;
    };

    try
    {
        pushFrame(functionIndex, 0, 0, 0, {});
        while (pc < program.m_cmdList.size())
        {
            const auto& cmd = program.m_cmdList[pc++];
            const auto registerBase = funcAddrStack.back().m_registerBase;
            const auto stackBase = funcAddrStack.back().m_stackBase;
            const auto reg = [&](size_t slot) -> TinaVal& { return registers[registerBase + slot]; };
            const auto directSlot = [&](bool createGlobal = false) -> TinaSlot&
            {
                switch (cmd.m_targetKind)
                {
                case ILLocationKind::GLOBAL:
                    if (createGlobal)
                        return globals[program.m_strLiteral[cmd.m_B]];
                    return globalSlot(cmd.m_B, cmd.m_location);
                case ILLocationKind::LOCAL:
                    if (cmd.m_B == 0 || cmd.m_B > sp)
                        throw TinaError(cmd.m_location, "stack offset is out of bounds");
                    return stack[sp - cmd.m_B];
                case ILLocationKind::ELEMENT:
                    return elementAt(reg(cmd.m_B), reg(cmd.m_C), cmd.m_location);
                case ILLocationKind::INDIRECT:
                case ILLocationKind::NONE:
                    throw TinaError(cmd.m_location, "expected a direct location");
                }
                throw TinaError(cmd.m_location, "unknown location kind");
            };

            switch (cmd.m_type)
			{
            case ILCommandType::LOAD_CONST:
                reg(cmd.m_A) = program.m_constVal[cmd.m_B];
                break;
            case ILCommandType::MOV:
			{
                auto value = cmd.m_B == TINA_SP_REGISTER ? TinaVal(static_cast<int64_t>(sp)) : reg(cmd.m_B);
                if (cmd.m_A == TINA_SP_REGISTER)
				{
                    if (value.m_type != TinaValType::INT || value.m_data.m_valI < 0)
                        throw TinaError(cmd.m_location, "Tina SP requires a non-negative integer");
                    setStackPointer(static_cast<uint64_t>(value.m_data.m_valI), cmd.m_location);
				}
                else
                    reg(cmd.m_A) = std::move(value);
                break;
			}
            case ILCommandType::LOAD:
                if (cmd.m_targetKind == ILLocationKind::INDIRECT)
                    reg(cmd.m_A) = *resolveReference(reg(cmd.m_B), cmd.m_location);
                else
                    reg(cmd.m_A) = directSlot().value();
                break;
            case ILCommandType::STORE:
                if (cmd.m_targetKind == ILLocationKind::INDIRECT)
                    *resolveReference(reg(cmd.m_B), cmd.m_location) = reg(cmd.m_A);
                else
                    directSlot(true).value() = reg(cmd.m_A);
                break;
            case ILCommandType::CHECK_LOCATION:
                directSlot();
                break;
            case ILCommandType::ADDRESS_OF:
                if (cmd.m_targetKind == ILLocationKind::INDIRECT)
                    reg(cmd.m_A) = reg(cmd.m_B);
                else
                    reg(cmd.m_A) = directSlot().takeAddress();
                break;
            case ILCommandType::DEREF:
                resolveReference(reg(cmd.m_A), cmd.m_location);
                break;
            case ILCommandType::MAKE_ARRAY:
            {
                auto array = std::make_shared<TinaArray>();
                array->m_elements.reserve(cmd.m_C);
                for (size_t index = 0; index < cmd.m_C; ++index)
                    array->m_elements.emplace_back(reg(cmd.m_B + index));
                reg(cmd.m_A) = TinaVal(array);
                break;
			}
            case ILCommandType::NEG:
                reg(cmd.m_A) = valNegate(reg(cmd.m_B), cmd.m_location);
                break;
            case ILCommandType::NOT:
                reg(cmd.m_A) = !valCondition(reg(cmd.m_B), cmd.m_location);
                break;
            case ILCommandType::BOOL:
                reg(cmd.m_A) = valCondition(reg(cmd.m_B), cmd.m_location);
                break;
            case ILCommandType::BINARY:
                reg(cmd.m_A) = valBinary(cmd.m_binaryOp, reg(cmd.m_B), reg(cmd.m_C), cmd.m_location);
                break;
			case ILCommandType::JMP:
                pc = cmd.m_A;
                break;
            case ILCommandType::JMP_IF_FALSE:
                if (!valCondition(reg(cmd.m_A), cmd.m_location))
                    pc = cmd.m_B;
                break;
            case ILCommandType::JMP_IF_TRUE:
                if (valCondition(reg(cmd.m_A), cmd.m_location))
                    pc = cmd.m_B;
                break;
            case ILCommandType::ADD_SP:
                if (cmd.m_A > stack.max_size() - sp)
                    throw TinaError(cmd.m_location, "Tina data stack is too large");
                setStackPointer(sp + cmd.m_A, cmd.m_location);
                break;
            case ILCommandType::RESTORE_SP:
                setStackPointer(stackBase, cmd.m_location);
                break;
			case ILCommandType::CALL:
			{
                const auto& callee = reg(cmd.m_B);
                if (callee.m_type != TinaValType::FUNC_PTR)
                    throw TinaError(cmd.m_location, "expected a function");
                pushFrame(callee.m_data.m_funcIndex, registerBase + cmd.m_C, cmd.m_D,
                          registerBase + cmd.m_A, cmd.m_location);
                break;
            }
			case ILCommandType::PRINT:
                m_output(reg(cmd.m_A).toStr());
                break;
			case ILCommandType::RET:
            case ILCommandType::RET_NIL:
            {
                auto result = cmd.m_type == ILCommandType::RET ? reg(cmd.m_A) : TinaVal();
                if (funcAddrStack.size() == 1)
                    return result;

                const auto frame = funcAddrStack.back();
                funcAddrStack.pop_back();
                registers.resize(frame.m_registerBase);
                registers[frame.m_returnRegister] = std::move(result);
                pc = frame.m_returnAddr;
                break;
            }
            }
        }
        throw TinaError({}, "missing return instruction");
	}
    catch (TinaError& error)
	{
        for (size_t index = funcAddrStack.size(); index > 1; --index)
        {
            const auto& callee = funcAddrStack[index - 1];
            const auto& caller = funcAddrStack[index - 2];
            error.m_callStack.emplace_back(program.m_functions[caller.m_functionIndex].m_name, callee.m_callLocation);
        }
        throw;
	}
}
}
