#include "TinaBytecode.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <ostream>

namespace tzw
{
namespace
{
constexpr std::string_view MAGIC{"TINA\0IL", 7};
constexpr uint8_t VERSION = 1;
constexpr uint64_t BYTECODE_SP_REGISTER = std::numeric_limits<uint64_t>::max();
constexpr size_t INSTRUCTION_SIZE = 3 + 6 * sizeof(uint64_t);

// Version 1 uses one-byte tags and little-endian 64-bit operands, lengths and indices.
void writeByte(std::ostream& output, uint8_t value)
{
    output.write(reinterpret_cast<const char*>(&value), 1);
}

void writeNumber(std::ostream& output, uint64_t value)
{
    uint8_t bytes[sizeof(value)];
    for (auto& byte : bytes)
    {
        byte = static_cast<uint8_t>(value);
        value >>= 8;
    }
    output.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
}

template<class T, class U>
T bitCopy(U value)
{
    static_assert(sizeof(T) == sizeof(U));
    T copy;
    std::memcpy(&copy, &value, sizeof(copy));
    return copy;
}

static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == sizeof(uint64_t));

class BytecodeReader
{
public:
    explicit BytecodeReader(std::string_view bytes) : m_bytes(bytes) {}

    std::string_view take(size_t size)
    {
        if (size > m_bytes.size())
            throw TinaError({}, "truncated Tina bytecode");
        const auto value = m_bytes.substr(0, size);
        m_bytes.remove_prefix(size);
        return value;
    }

    uint8_t byte() { return static_cast<uint8_t>(take(1).front()); }

    uint64_t number()
    {
        uint64_t result = 0;
        unsigned shift = 0;
        for (unsigned char value : take(sizeof(result)))
        {
            result |= static_cast<uint64_t>(value) << shift;
            shift += 8;
        }
        return result;
    }

    size_t index(bool allowSP = false)
    {
        const auto value = number();
        if (allowSP && value == BYTECODE_SP_REGISTER)
            return TINA_SP_REGISTER;
        if (value > std::numeric_limits<size_t>::max())
            throw TinaError({}, "Tina bytecode operand exceeds the host index range");
        return static_cast<size_t>(value);
    }

    size_t count(size_t minimumSize)
    {
        const auto value = index();
        if (value > m_bytes.size() / minimumSize)
            throw TinaError({}, "truncated Tina bytecode section");
        return value;
    }

    bool boolean()
    {
        const auto value = byte();
        if (value > 1)
            throw TinaError({}, "invalid Tina bytecode Boolean");
        return value != 0;
    }

    bool empty() const { return m_bytes.empty(); }

private:
    std::string_view m_bytes;
};

void validateLayout(const TinaProgram& program)
{
    const auto& functions = program.m_functions;
    const auto& commands = program.m_cmdList;
    if (functions.empty() || functions.front().m_entryAddr != 0 || functions.front().m_argCount != 0)
        throw TinaError({}, "missing or invalid Tina top-level function");
    for (size_t index = 0; index < functions.size(); ++index)
    {
        const auto& function = functions[index];
        const auto begin = function.m_entryAddr;
        const auto end = index + 1 < functions.size() ? functions[index + 1].m_entryAddr : commands.size();
        if (begin >= end || end > commands.size() || function.m_argCount > function.m_varCount)
            throw TinaError({}, "invalid Tina bytecode function layout");
        if (commands[end - 1].m_type != ILCommandType::RET && commands[end - 1].m_type != ILCommandType::RET_NIL)
            throw TinaError({}, "Tina bytecode function must end with a return");
        for (size_t pc = begin; pc < end; ++pc)
        {
            const auto& command = commands[pc];
            switch (command.m_type)
            {
            case ILCommandType::JMP:
            case ILCommandType::JMP_IF_FALSE:
            case ILCommandType::JMP_IF_TRUE:
            {
                const auto target = command.m_type == ILCommandType::JMP ? command.m_A : command.m_B;
                if (target < begin || target >= end)
                    throw TinaError(command.m_location, "Tina bytecode jump leaves its function");
                break;
            }
            case ILCommandType::LOAD_CONST:
                if (command.m_B >= program.m_constVal.size())
                    throw TinaError(command.m_location, "invalid Tina bytecode constant index");
                break;
            case ILCommandType::LOAD:
            case ILCommandType::STORE:
            case ILCommandType::CHECK_LOCATION:
            case ILCommandType::ADDRESS_OF:
                if (command.m_targetKind == ILLocationKind::NONE ||
                    (command.m_targetKind == ILLocationKind::GLOBAL && command.m_B >= program.m_globalNames.size()))
                    throw TinaError(command.m_location, "invalid Tina bytecode storage location");
                break;
            default:
                break;
            }
        }
    }
    for (const auto& entry : program.m_entries)
        if (entry.second >= functions.size())
            throw TinaError({}, "invalid Tina bytecode named entry");
    for (const auto& constant : program.m_constVal)
        if (constant.m_type == TinaValType::FUNC_PTR && constant.m_data.m_funcIndex >= functions.size())
            throw TinaError({}, "invalid Tina bytecode function constant");
}
}

bool isTinaBytecode(std::string_view bytes)
{
    return bytes.substr(0, MAGIC.size()) == MAGIC;
}

void serializeTinaProgram(const TinaProgram& program, std::ostream& output)
{
    validateLayout(program);

    std::vector<std::pair<std::string_view, size_t>> entries(program.m_entries.begin(), program.m_entries.end());
    std::sort(entries.begin(), entries.end());
    std::vector<std::string_view> strings;
    std::unordered_map<std::string_view, size_t> stringIndices;
    const auto intern = [&](std::string_view string)
    {
        if (stringIndices.emplace(string, strings.size()).second)
            strings.push_back(string);
    };
    for (const auto& constant : program.m_constVal)
    {
        if (constant.m_type == TinaValType::STRING)
            intern(constant.m_string);
        if (constant.m_type == TinaValType::ARRAY || constant.m_type == TinaValType::REF)
            throw TinaError({}, "Tina bytecode constants must be scalars or function indices");
    }
    for (const auto& name : program.m_globalNames)
        intern(name);
    for (const auto& function : program.m_functions)
        intern(function.m_name);
    for (const auto& entry : entries)
        intern(entry.first);

    output.write(MAGIC.data(), MAGIC.size());
    writeByte(output, VERSION);
    writeNumber(output, strings.size());
    for (const auto string : strings)
    {
        writeNumber(output, string.size());
        output.write(string.data(), string.size());
    }
    writeByte(output, program.m_hasTopLevelStatements);
    writeNumber(output, program.m_constVal.size());
    for (const auto& constant : program.m_constVal)
    {
        writeByte(output, static_cast<uint8_t>(constant.m_type));
        switch (constant.m_type)
        {
        case TinaValType::NIL: break;
        case TinaValType::INT: writeNumber(output, bitCopy<uint64_t>(constant.m_data.m_valI)); break;
        case TinaValType::FLOAT: writeNumber(output, bitCopy<uint64_t>(constant.m_data.m_valF)); break;
        case TinaValType::STRING: writeNumber(output, stringIndices.at(constant.m_string)); break;
        case TinaValType::BOOL: writeByte(output, constant.m_data.m_valB); break;
        case TinaValType::FUNC_PTR: writeNumber(output, constant.m_data.m_funcIndex); break;
        default: throw TinaError({}, "unsupported Tina bytecode constant type");
        }
    }
    writeNumber(output, program.m_globalNames.size());
    for (const auto& name : program.m_globalNames)
        writeNumber(output, stringIndices.at(name));
    writeNumber(output, program.m_functions.size());
    for (const auto& function : program.m_functions)
    {
        writeNumber(output, stringIndices.at(function.m_name));
        writeNumber(output, function.m_entryAddr);
        writeNumber(output, function.m_argCount);
        writeNumber(output, function.m_varCount);
        writeNumber(output, function.m_registerCount);
    }
    writeNumber(output, entries.size());
    for (const auto& entry : entries)
    {
        writeNumber(output, stringIndices.at(entry.first));
        writeNumber(output, entry.second);
    }
    writeNumber(output, program.m_cmdList.size());
    for (const auto& command : program.m_cmdList)
    {
        writeByte(output, static_cast<uint8_t>(command.m_type));
        writeNumber(output, command.m_location.m_line);
        writeNumber(output, command.m_location.m_column);
        const bool move = command.m_type == ILCommandType::MOV;
        writeNumber(output, move && command.m_A == TINA_SP_REGISTER ? BYTECODE_SP_REGISTER : command.m_A);
        writeNumber(output, move && command.m_B == TINA_SP_REGISTER ? BYTECODE_SP_REGISTER : command.m_B);
        writeNumber(output, command.m_C);
        writeNumber(output, command.m_D);
        writeByte(output, static_cast<uint8_t>(command.m_binaryOp));
        writeByte(output, static_cast<uint8_t>(command.m_targetKind));
    }
    if (!output)
        throw TinaError({}, "could not write Tina bytecode");
}

TinaProgram unserializeTinaProgram(std::string_view bytes)
{
    if (!isTinaBytecode(bytes))
        throw TinaError({}, "invalid Tina bytecode header");
    BytecodeReader reader(bytes.substr(MAGIC.size()));
    if (reader.byte() != VERSION)
        throw TinaError({}, "unsupported Tina bytecode version");

    std::vector<std::string_view> strings;
    const auto stringCount = reader.count(sizeof(uint64_t));
    strings.reserve(stringCount);
    for (size_t index = 0; index < stringCount; ++index)
        strings.push_back(reader.take(reader.index()));
    const auto readString = [&]()
    {
        const auto index = reader.index();
        if (index >= strings.size())
            throw TinaError({}, "invalid Tina bytecode string index");
        return std::string(strings[index]);
    };

    TinaProgram program;
    program.m_hasTopLevelStatements = reader.boolean();
    const auto constantCount = reader.count(1);
    program.m_constVal.reserve(constantCount);
    for (size_t index = 0; index < constantCount; ++index)
    {
        switch (static_cast<TinaValType>(reader.byte()))
        {
        case TinaValType::NIL: program.m_constVal.emplace_back(); break;
        case TinaValType::INT: program.m_constVal.emplace_back(bitCopy<int64_t>(reader.number())); break;
        case TinaValType::FLOAT: program.m_constVal.emplace_back(bitCopy<double>(reader.number())); break;
        case TinaValType::STRING: program.m_constVal.emplace_back(readString()); break;
        case TinaValType::BOOL: program.m_constVal.emplace_back(reader.boolean()); break;
        case TinaValType::FUNC_PTR: program.m_constVal.push_back(TinaVal::makeFunction(reader.index())); break;
        default: throw TinaError({}, "unsupported Tina bytecode constant type");
        }
    }
    const auto globalCount = reader.count(sizeof(uint64_t));
    program.m_globalNames.reserve(globalCount);
    for (size_t index = 0; index < globalCount; ++index)
        program.m_globalNames.push_back(readString());
    const auto functionCount = reader.count(5 * sizeof(uint64_t));
    program.m_functions.reserve(functionCount);
    for (size_t index = 0; index < functionCount; ++index)
        program.m_functions.push_back({readString(), reader.index(), reader.index(), reader.index(), reader.index()});
    const auto entryCount = reader.count(2 * sizeof(uint64_t));
    for (size_t index = 0; index < entryCount; ++index)
    {
        auto name = readString();
        if (!program.m_entries.emplace(std::move(name), reader.index()).second)
            throw TinaError({}, "duplicate Tina bytecode named entry");
    }
    const auto instructionCount = reader.count(INSTRUCTION_SIZE);
    program.m_cmdList.reserve(instructionCount);
    for (size_t index = 0; index < instructionCount; ++index)
    {
        const auto opcode = reader.byte();
        if (opcode > static_cast<uint8_t>(ILCommandType::RET_NIL))
            throw TinaError({}, "unknown Tina bytecode instruction");
        ILCmd command{static_cast<ILCommandType>(opcode), {reader.index(), reader.index()}};
        const bool move = command.m_type == ILCommandType::MOV;
        command.m_A = reader.index(move);
        command.m_B = reader.index(move);
        command.m_C = reader.index();
        command.m_D = reader.index();
        const auto binaryOp = reader.byte();
        const auto targetKind = reader.byte();
        if (binaryOp > static_cast<uint8_t>(TokenType::TOKEN_TYPE_OP_ADDRESS_OF) ||
            targetKind > static_cast<uint8_t>(ILLocationKind::NONE))
            throw TinaError(command.m_location, "unknown Tina bytecode operand kind");
        command.m_binaryOp = static_cast<TokenType>(binaryOp);
        command.m_targetKind = static_cast<ILLocationKind>(targetKind);
        program.m_cmdList.push_back(command);
    }
    if (!reader.empty())
        throw TinaError({}, "unexpected data after Tina bytecode");
    validateLayout(program);
    return program;
}
}
