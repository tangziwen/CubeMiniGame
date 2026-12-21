#include "TinaBytecode.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <ostream>

namespace tzw
{
namespace
{
constexpr char MAGIC[] = "TINA\0IL";
constexpr size_t MAGIC_SIZE = sizeof(MAGIC) - 1;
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
    for (uint8_t& byte : bytes)
    {
        byte = static_cast<uint8_t>(value);
        value >>= 8;
    }
    output.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
}

uint64_t numberBits(double value)
{
    uint64_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == sizeof(uint64_t));

class BytecodeReader
{
public:
    explicit BytecodeReader(const std::string& bytes) : m_bytes(bytes) {}

    uint8_t byte()
    {
        if (empty())
            throw TinaError({}, "truncated Tina bytecode");
        return static_cast<uint8_t>(m_bytes[m_offset++]);
    }

    uint64_t number()
    {
        uint64_t result = 0;
        for (unsigned shift = 0; shift < 64; shift += 8)
            result |= static_cast<uint64_t>(byte()) << shift;
        return result;
    }

    int64_t integer()
    {
        const uint64_t bits = number();
        int64_t value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    double real()
    {
        const uint64_t bits = number();
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    size_t index(bool allowSP = false)
    {
        const uint64_t value = number();
        if (allowSP && value == BYTECODE_SP_REGISTER)
            return TINA_SP_REGISTER;
        if (value > std::numeric_limits<size_t>::max())
            throw TinaError({}, "Tina bytecode operand exceeds the host index range");
        return static_cast<size_t>(value);
    }

    size_t count(size_t minimumSize)
    {
        const size_t value = index();
        if (value > (m_bytes.size() - m_offset) / minimumSize)
            throw TinaError({}, "truncated Tina bytecode section");
        return value;
    }

    bool boolean()
    {
        const uint8_t value = byte();
        if (value > 1)
            throw TinaError({}, "invalid Tina bytecode Boolean");
        return value != 0;
    }

    void readStringTable()
    {
        const size_t stringCount = count(sizeof(uint64_t));
        m_strings.reserve(stringCount);
        for (size_t i = 0; i < stringCount; ++i)
        {
            const size_t length = index();
            if (length > m_bytes.size() - m_offset)
                throw TinaError({}, "truncated Tina bytecode");
            m_strings.emplace_back(m_bytes, m_offset, length);
            m_offset += length;
        }
    }

    const std::string& readString()
    {
        const size_t id = index();
        if (id >= m_strings.size())
            throw TinaError({}, "invalid Tina bytecode string index");
        return m_strings[id];
    }

    bool empty() const { return m_offset == m_bytes.size(); }

private:
    const std::string& m_bytes;
    size_t m_offset = MAGIC_SIZE;
    std::vector<std::string> m_strings;
};

void validateLayout(const TinaProgram& program)
{
    const std::vector<TinaFunctionInfo>& functions = program.m_functions;
    const std::vector<ILCmd>& commands = program.m_cmdList;
    if (functions.empty() || functions.front().m_entryAddr != 0 || functions.front().m_argCount != 0)
        throw TinaError({}, "missing or invalid Tina top-level function");
    for (size_t index = 0; index < functions.size(); ++index)
    {
        const TinaFunctionInfo& function = functions[index];
        const size_t begin = function.m_entryAddr;
        const size_t end = index + 1 < functions.size() ? functions[index + 1].m_entryAddr : commands.size();
        if (begin >= end || end > commands.size() || function.m_argCount > function.m_varCount)
            throw TinaError({}, "invalid Tina bytecode function layout");
        if (commands[end - 1].m_type != ILCommandType::RET && commands[end - 1].m_type != ILCommandType::RET_NIL)
            throw TinaError({}, "Tina bytecode function must end with a return");
        for (size_t pc = begin; pc < end; ++pc)
        {
            const ILCmd& command = commands[pc];
            switch (command.m_type)
            {
            case ILCommandType::JMP:
            case ILCommandType::JMP_IF_FALSE:
            case ILCommandType::JMP_IF_TRUE:
            {
                const size_t target = command.m_type == ILCommandType::JMP ? command.m_A : command.m_B;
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
    for (const TinaVal& constant : program.m_constVal)
        if (constant.m_type == TinaValType::FUNC_PTR && constant.m_data.m_funcIndex >= functions.size())
            throw TinaError({}, "invalid Tina bytecode function constant");
}
}

bool isTinaBytecode(const std::string& bytes)
{
    return bytes.compare(0, MAGIC_SIZE, MAGIC, MAGIC_SIZE) == 0;
}

void serializeTinaProgram(const TinaProgram& program, std::ostream& output)
{
    validateLayout(program);

    std::vector<std::pair<std::string, size_t>> entries(program.m_entries.begin(), program.m_entries.end());
    std::sort(entries.begin(), entries.end());
    std::vector<std::string> strings;
    std::unordered_map<std::string, size_t> stringIndices;
    const auto intern = [&](const std::string& string)
    {
        if (stringIndices.emplace(string, strings.size()).second)
            strings.push_back(string);
    };
    for (const TinaVal& constant : program.m_constVal)
    {
        if (constant.m_type == TinaValType::STRING)
            intern(constant.m_string);
        if (constant.m_type == TinaValType::ARRAY || constant.m_type == TinaValType::REF)
            throw TinaError({}, "Tina bytecode constants must be scalars or function indices");
    }
    for (const std::string& name : program.m_globalNames)
        intern(name);
    for (const TinaFunctionInfo& function : program.m_functions)
        intern(function.m_name);
    for (const auto& entry : entries)
        intern(entry.first);

    output.write(MAGIC, MAGIC_SIZE);
    writeByte(output, VERSION);
    writeNumber(output, strings.size());
    for (const std::string& string : strings)
    {
        writeNumber(output, string.size());
        output.write(string.data(), string.size());
    }
    writeByte(output, program.m_hasTopLevelStatements);
    writeNumber(output, program.m_constVal.size());
    for (const TinaVal& constant : program.m_constVal)
    {
        writeByte(output, static_cast<uint8_t>(constant.m_type));
        switch (constant.m_type)
        {
        case TinaValType::NIL: break;
        case TinaValType::INT: writeNumber(output, static_cast<uint64_t>(constant.m_data.m_valI)); break;
        case TinaValType::FLOAT: writeNumber(output, numberBits(constant.m_data.m_valF)); break;
        case TinaValType::STRING: writeNumber(output, stringIndices.at(constant.m_string)); break;
        case TinaValType::BOOL: writeByte(output, constant.m_data.m_valB); break;
        case TinaValType::FUNC_PTR: writeNumber(output, constant.m_data.m_funcIndex); break;
        default: throw TinaError({}, "unsupported Tina bytecode constant type");
        }
    }
    writeNumber(output, program.m_globalNames.size());
    for (const std::string& name : program.m_globalNames)
        writeNumber(output, stringIndices.at(name));
    writeNumber(output, program.m_functions.size());
    for (const TinaFunctionInfo& function : program.m_functions)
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
    for (const ILCmd& command : program.m_cmdList)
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

TinaProgram unserializeTinaProgram(const std::string& bytes)
{
    if (!isTinaBytecode(bytes))
        throw TinaError({}, "invalid Tina bytecode header");
    BytecodeReader reader(bytes);
    if (reader.byte() != VERSION)
        throw TinaError({}, "unsupported Tina bytecode version");

    reader.readStringTable();
    TinaProgram program;
    program.m_hasTopLevelStatements = reader.boolean();
    const size_t constantCount = reader.count(1);
    program.m_constVal.reserve(constantCount);
    for (size_t index = 0; index < constantCount; ++index)
    {
        switch (static_cast<TinaValType>(reader.byte()))
        {
        case TinaValType::NIL: program.m_constVal.emplace_back(); break;
        case TinaValType::INT: program.m_constVal.emplace_back(reader.integer()); break;
        case TinaValType::FLOAT: program.m_constVal.emplace_back(reader.real()); break;
        case TinaValType::STRING: program.m_constVal.emplace_back(reader.readString()); break;
        case TinaValType::BOOL: program.m_constVal.emplace_back(reader.boolean()); break;
        case TinaValType::FUNC_PTR: program.m_constVal.push_back(TinaVal::makeFunction(reader.index())); break;
        default: throw TinaError({}, "unsupported Tina bytecode constant type");
        }
    }
    const size_t globalCount = reader.count(sizeof(uint64_t));
    program.m_globalNames.reserve(globalCount);
    for (size_t index = 0; index < globalCount; ++index)
        program.m_globalNames.push_back(reader.readString());
    const size_t functionCount = reader.count(5 * sizeof(uint64_t));
    program.m_functions.reserve(functionCount);
    for (size_t index = 0; index < functionCount; ++index)
        program.m_functions.push_back({reader.readString(), reader.index(), reader.index(), reader.index(), reader.index()});
    const size_t entryCount = reader.count(2 * sizeof(uint64_t));
    for (size_t index = 0; index < entryCount; ++index)
    {
        const std::string& name = reader.readString();
        if (!program.m_entries.emplace(name, reader.index()).second)
            throw TinaError({}, "duplicate Tina bytecode named entry");
    }
    const size_t instructionCount = reader.count(INSTRUCTION_SIZE);
    program.m_cmdList.reserve(instructionCount);
    for (size_t index = 0; index < instructionCount; ++index)
    {
        const uint8_t opcode = reader.byte();
        if (opcode > static_cast<uint8_t>(ILCommandType::RET_NIL))
            throw TinaError({}, "unknown Tina bytecode instruction");
        ILCmd command{static_cast<ILCommandType>(opcode), {reader.index(), reader.index()}};
        const bool move = command.m_type == ILCommandType::MOV;
        command.m_A = reader.index(move);
        command.m_B = reader.index(move);
        command.m_C = reader.index();
        command.m_D = reader.index();
        const uint8_t binaryOp = reader.byte();
        const uint8_t targetKind = reader.byte();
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
