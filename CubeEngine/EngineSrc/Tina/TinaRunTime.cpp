
#include "TinaRunTime.h"

#include <algorithm>
#include <iostream>

namespace tzw
{
namespace
{
constexpr size_t MAX_CALL_DEPTH = 256;

size_t elementIndex(const TinaVal& array, const TinaVal& subscript, TinaSourceLocation location)
{
    if (array.m_type != TinaValType::ARRAY || !array.m_array)
        throw TinaError(location, "subscript requires an array");
    if (subscript.m_type != TinaValType::INT)
        throw TinaError(location, "array index must be an integer");
    const int64_t index = subscript.m_data.m_valI;
    if (index < 0 || static_cast<uint64_t>(index) >= array.m_array->size())
        throw TinaError(location, "array index " + std::to_string(index) + " is out of bounds");
    return static_cast<size_t>(index);
}

size_t functionAt(const TinaProgram& program, size_t instruction)
{
    const auto next = std::upper_bound(program.m_functions.begin(), program.m_functions.end(), instruction,
        [](size_t pc, const TinaFunctionInfo& function) { return pc < function.m_entryAddr; });
    return static_cast<size_t>(next - program.m_functions.begin() - 1);
}
}

struct TinaRunTime::Globals
{
    explicit Globals(size_t count) : m_values(std::make_shared<TinaStorage>(TinaAddressRegion::GLOBAL)), m_bound(count)
    {
        m_values->resize(count);
    }

    std::shared_ptr<TinaStorage> m_values;
    std::vector<bool> m_bound;
};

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

    Globals globals(program->m_globalNames.size());
    for (size_t slot = 0; slot < program->m_globalNames.size(); ++slot)
    {
        const std::string& name = program->m_globalNames[slot];
        const auto input = inputs.find(name);
        if (input != inputs.end())
            (*globals.m_values)[slot] = input->second;
        else
        {
            const auto function = program->m_entries.find(name);
            if (function == program->m_entries.end())
                continue;
            (*globals.m_values)[slot] = TinaVal::makeFunction(function->second);
        }
        globals.m_bound[slot] = true;
    }

    auto entry = program->m_entries.end();
    if (!functionName.empty())
    {
        entry = program->m_entries.find(functionName);
        if (entry == program->m_entries.end())
            throw TinaError({}, "unknown entry function '" + functionName + "'");
    }
    else if (!program->m_hasTopLevelStatements)
        entry = program->m_entries.find("main");

    if (entry == program->m_entries.end())
        return run(*program, 0, globals, state);
    run(*program, 0, globals, state);
    return run(*program, entry->second, globals, state);
}

TinaVal TinaRunTime::run(const TinaProgram& program, size_t functionIndex, Globals& globals,
                         TinaExecutionState* state) const
{
    const TinaFunctionInfo& entry = program.m_functions.at(functionIndex);
    if (entry.m_argCount != 0)
        throw TinaError({}, "'" + entry.m_name + "' expects " + std::to_string(entry.m_argCount) + " arguments, got 0");

    const std::shared_ptr<TinaStorage> stack = std::make_shared<TinaStorage>(TinaAddressRegion::STACK);
    std::vector<TinaVal> registers(entry.m_registerCount);
    size_t pc = entry.m_entryAddr;
    size_t registerBase = 0;
    size_t dataBase = 0;
    size_t depth = 1;
    // Generated calls have a fixed height. Hand-written IL may leave extra stack slots live across a call.
    std::unordered_map<size_t, size_t> extraCallerSlots;

    const auto resizeStack = [&](size_t size)
    {
        stack->resize(size);
        if (state)
            state->m_sp = size;
    };
    resizeStack(entry.m_varCount);

    const auto callSite = [&](size_t base)
    {
        const TinaVal& address = (*stack)[base - 1];
        if (address.m_type != TinaValType::REF || address.addressRegion() != TinaAddressRegion::CODE ||
            address.addressIndex() == 0 || address.addressIndex() > program.m_cmdList.size())
            throw TinaError({}, "invalid Tina return address");
        const size_t site = static_cast<size_t>(address.addressIndex() - 1);
        if (program.m_cmdList[site].m_type != ILCommandType::CALL)
            throw TinaError({}, "return address does not follow a call");
        return site;
    };

    const auto callerBase = [&](size_t header, size_t caller)
    {
        const auto extra = extraCallerSlots.find(header);
        const size_t temporaryCount = extra == extraCallerSlots.end() ? 0 : extra->second;
        return header - program.m_functions[caller].m_varCount - temporaryCount;
    };

    try
    {
        while (pc < program.m_cmdList.size())
        {
            const ILCmd& cmd = program.m_cmdList[pc++];
            const auto reg = [&](size_t index) -> TinaVal&
            {
                if (index >= registers.size() - registerBase)
                    throw TinaError(cmd.m_location, "register index is out of bounds");
                return registers[registerBase + index];
            };
            const auto operandLocation = [&](bool writing = false) -> TinaStorage::Location
            {
                switch (cmd.m_targetKind)
                {
                case ILLocationKind::GLOBAL:
                    if (!writing && !globals.m_bound.at(cmd.m_B))
                        throw TinaError(cmd.m_location, "global '" + program.m_globalNames.at(cmd.m_B) + "' has no value");
                    return {globals.m_values, cmd.m_B};
                case ILLocationKind::LOCAL:
                    if (cmd.m_B == 0 || cmd.m_B > stack->size() - dataBase)
                        throw TinaError(cmd.m_location, "stack offset is out of bounds");
                    return {stack, stack->size() - cmd.m_B};
                case ILLocationKind::ELEMENT:
                {
                    const TinaVal& array = reg(cmd.m_B);
                    return {array.m_array, elementIndex(array, reg(cmd.m_C), cmd.m_location)};
                }
                case ILLocationKind::INDIRECT:
                    return TinaStorage::resolve(reg(cmd.m_B), cmd.m_location);
                default:
                    throw TinaError(cmd.m_location, "expected a storage location");
                }
            };

            switch (cmd.m_type)
            {
            case ILCommandType::LOAD_CONST:
                reg(cmd.m_A) = program.m_constVal.at(cmd.m_B);
                break;
            case ILCommandType::MOV:
            {
                TinaVal value = cmd.m_B == TINA_SP_REGISTER ? stack->stackPointer() : reg(cmd.m_B);
                if (cmd.m_A == TINA_SP_REGISTER)
                {
                    const size_t size = stack->stackPosition(value, cmd.m_location);
                    if (size < dataBase + program.m_functions[functionIndex].m_varCount)
                        throw TinaError(cmd.m_location, "SP is below the current frame's data");
                    resizeStack(size);
                }
                else
                    reg(cmd.m_A) = std::move(value);
                break;
            }
            case ILCommandType::LOAD:
                reg(cmd.m_A) = TinaVal(operandLocation().value());
                break;
            case ILCommandType::STORE:
                operandLocation(true).value() = reg(cmd.m_A);
                if (cmd.m_targetKind == ILLocationKind::GLOBAL)
                    globals.m_bound[cmd.m_B] = true;
                break;
            case ILCommandType::CHECK_LOCATION:
                operandLocation();
                break;
            case ILCommandType::ADDRESS_OF:
            {
                const TinaStorage::Location slot = operandLocation();
                reg(cmd.m_A) = slot.m_storage->addressOf(slot.m_index);
                break;
            }
            case ILCommandType::CLEAR_REGS:
                if (cmd.m_A > registers.size() - registerBase || cmd.m_B > registers.size() - registerBase - cmd.m_A)
                    throw TinaError(cmd.m_location, "temporary register range is out of bounds");
                std::fill_n(registers.begin() + registerBase + cmd.m_A, cmd.m_B, TinaVal{});
                break;
            case ILCommandType::MAKE_ARRAY:
            {
                std::vector<TinaVal> values;
                values.reserve(cmd.m_C);
                for (size_t i = 0; i < cmd.m_C; ++i)
                    values.push_back(reg(cmd.m_B + i));
                reg(cmd.m_A) = TinaVal(std::make_shared<TinaArray>(std::move(values)));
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
                if (cmd.m_A > stack->maxSize() - stack->size())
                    throw TinaError(cmd.m_location, "Tina data stack is too large");
                resizeStack(stack->size() + cmd.m_A);
                break;
            case ILCommandType::CALL:
            {
                const TinaVal& callee = reg(cmd.m_B);
                if (callee.m_type != TinaValType::FUNC_PTR || callee.m_data.m_funcIndex >= program.m_functions.size())
                    throw TinaError(cmd.m_location, "expected a function");
                const size_t target = callee.m_data.m_funcIndex;
                const TinaFunctionInfo& function = program.m_functions[target];
                if (cmd.m_D != function.m_argCount)
                    throw TinaError(cmd.m_location, "'" + function.m_name + "' expects " +
                                    std::to_string(function.m_argCount) + " arguments, got " + std::to_string(cmd.m_D));
                if (depth >= MAX_CALL_DEPTH)
                    throw TinaError(cmd.m_location, "maximum Tina call depth exceeded");
                const size_t header = stack->size();
                const size_t extra = header - dataBase - program.m_functions[functionIndex].m_varCount;
                if (extra)
                    extraCallerSlots.emplace(header, extra);
                if (function.m_varCount >= stack->maxSize() - header || function.m_varCount < cmd.m_D)
                    throw TinaError(cmd.m_location, "invalid Tina frame size");
                resizeStack(header + 1 + function.m_varCount);
                (*stack)[header] = TinaVal::makeReference(TinaAddressRegion::CODE, pc);
                for (size_t i = 0; i < cmd.m_D; ++i)
                    (*stack)[header + 1 + i] = reg(cmd.m_C + i);
                const size_t nextRegisters = registers.size();
                registers.resize(nextRegisters + function.m_registerCount);
                dataBase = header + 1;
                registerBase = nextRegisters;
                functionIndex = target;
                pc = function.m_entryAddr;
                ++depth;
                break;
            }
            case ILCommandType::PRINT:
                m_output(reg(cmd.m_A).toStr());
                break;
            case ILCommandType::RET:
            case ILCommandType::RET_NIL:
            {
                TinaVal result = cmd.m_type == ILCommandType::RET ? reg(cmd.m_A) : TinaVal{};
                if (depth == 1)
                {
                    resizeStack(0);
                    return result;
                }
                // The sole header slot is the return PC. Its CALL identifies both the caller and destination register.
                const size_t site = callSite(dataBase);
                functionIndex = functionAt(program, site);
                const TinaFunctionInfo& caller = program.m_functions[functionIndex];
                const size_t header = dataBase - 1;
                dataBase = callerBase(header, functionIndex);
                extraCallerSlots.erase(header);
                resizeStack(header);
                registers.resize(registerBase);
                registerBase -= caller.m_registerCount;
                reg(program.m_cmdList[site].m_A) = std::move(result);
                pc = site + 1;
                --depth;
                break;
            }
            }
        }
        throw TinaError({}, "missing return instruction");
    }
    catch (TinaError& error)
    {
        while (dataBase != 0)
        {
            const size_t site = callSite(dataBase);
            const size_t caller = functionAt(program, site);
            error.m_callStack.emplace_back(program.m_functions[caller].m_name, program.m_cmdList[site].m_location);
            dataBase = callerBase(dataBase - 1, caller);
        }
        if (state)
            state->m_sp = 0;
        throw;
    }
}
}
