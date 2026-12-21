#include "Tina/TinaBytecode.h"
#include "Tina/TinaRunTime.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

namespace
{
using namespace tzw;

std::string operatorName(TokenType token)
{
    switch (token)
    {
    case TokenType::TOKEN_TYPE_OP_PLUS: return "+";
    case TokenType::TOKEN_TYPE_OP_MINUS: return "-";
    case TokenType::TOKEN_TYPE_OP_MULTIPLY: return "*";
    case TokenType::TOKEN_TYPE_OP_DIVIDE: return "/";
    case TokenType::TOKEN_TYPE_OP_EQUAL: return "==";
    case TokenType::TOKEN_TYPE_OP_NOT_EQUAL: return "!=";
    case TokenType::TOKEN_TYPE_OP_LESS: return "<";
    case TokenType::TOKEN_TYPE_OP_LESS_OR_EQUAL: return "<=";
    case TokenType::TOKEN_TYPE_OP_GREATER: return ">";
    case TokenType::TOKEN_TYPE_OP_GREATER_OR_EQUAL: return ">=";
    default: return "token[" + std::to_string(static_cast<int>(token)) + ']';
    }
}

void dumpString(const std::string& text)
{
    constexpr char HEX[] = "0123456789abcdef";
    std::cout << '"';
    for (unsigned char byte : text)
    {
        switch (byte)
        {
        case '"': std::cout << "\\\""; break;
        case '\\': std::cout << "\\\\"; break;
        case '\n': std::cout << "\\n"; break;
        case '\r': std::cout << "\\r"; break;
        case '\t': std::cout << "\\t"; break;
        default:
            if (byte < 0x20 || byte == 0x7f)
                std::cout << "\\x" << HEX[byte >> 4] << HEX[byte & 0xf];
            else
                std::cout.put(static_cast<char>(byte));
            break;
        }
    }
    std::cout << '"';
}

void dumpConstant(const TinaVal& value)
{
    switch (value.m_type)
    {
    case TinaValType::NIL: std::cout << "nil"; break;
    case TinaValType::INT: std::cout << "int " << value.toStr(); break;
    case TinaValType::FLOAT: std::cout << "float " << value.toStr(); break;
    case TinaValType::BOOL: std::cout << "bool " << value.toStr(); break;
    case TinaValType::STRING:
        std::cout << "string ";
        dumpString(value.m_string);
        break;
    case TinaValType::FUNC_PTR: std::cout << "function[" << value.m_data.m_funcIndex << ']'; break;
    default: throw TinaError({}, "unsupported Tina IL constant type");
    }
}

void dumpLocation(const TinaProgram& program, const ILCmd& cmd)
{
    switch (cmd.m_targetKind)
    {
    case ILLocationKind::GLOBAL:
        std::cout << "global[" << cmd.m_B << "] /* ";
        dumpString(program.m_globalNames.at(cmd.m_B));
        std::cout << " */";
        break;
    case ILLocationKind::LOCAL:
        std::cout << "local[SP - " << cmd.m_B << ']';
        break;
    case ILLocationKind::ELEMENT:
        std::cout << "element[r" << cmd.m_B << ", r" << cmd.m_C << ']';
        break;
    case ILLocationKind::INDIRECT:
        std::cout << "[r" << cmd.m_B << ']';
        break;
    case ILLocationKind::NONE:
        std::cout << "<missing location>";
        break;
    }
}

void dumpInstruction(const TinaProgram& program, const ILCmd& cmd)
{
    constexpr const char* names[] = {
        "constant", "move", "load", "store", "check_location", "address_of", "clear_regs", "make_array",
        "negate", "not", "boolean", "binary", "jump", "jump_if_false", "jump_if_true", "add_sp",
        "call", "print", "return", "return_nil"
    };
    static_assert(sizeof(names) / sizeof(names[0]) == static_cast<size_t>(ILCommandType::RET_NIL) + 1);
    std::cout << names[static_cast<size_t>(cmd.m_type)];
    switch (cmd.m_type)
    {
    case ILCommandType::LOAD:
    case ILCommandType::ADDRESS_OF:
        std::cout << " r" << cmd.m_A << ", ";
        dumpLocation(program, cmd);
        break;
    case ILCommandType::STORE:
    case ILCommandType::CHECK_LOCATION:
        std::cout << ' ';
        dumpLocation(program, cmd);
        if (cmd.m_type == ILCommandType::STORE)
            std::cout << ", r" << cmd.m_A;
        break;
    case ILCommandType::LOAD_CONST:
        std::cout << " r" << cmd.m_A << ", const[" << cmd.m_B << ']';
        break;
    case ILCommandType::MOV:
        std::cout << ' ' << (cmd.m_A == TINA_SP_REGISTER ? "SP" : "r" + std::to_string(cmd.m_A))
                  << ", " << (cmd.m_B == TINA_SP_REGISTER ? "SP" : "r" + std::to_string(cmd.m_B));
        break;
    case ILCommandType::NEG:
    case ILCommandType::NOT:
    case ILCommandType::BOOL:
        std::cout << " r" << cmd.m_A << ", r" << cmd.m_B;
        break;
    case ILCommandType::BINARY:
        std::cout << " r" << cmd.m_A << ", r" << cmd.m_B << ", " << operatorName(cmd.m_binaryOp) << ", r" << cmd.m_C;
        break;
    case ILCommandType::CLEAR_REGS:
        std::cout << " r" << cmd.m_A << ", " << cmd.m_B;
        break;
    case ILCommandType::MAKE_ARRAY:
        std::cout << " r" << cmd.m_A << ", r" << cmd.m_B << ", " << cmd.m_C;
        break;
    case ILCommandType::JMP_IF_FALSE:
    case ILCommandType::JMP_IF_TRUE:
        std::cout << " r" << cmd.m_A << ", " << cmd.m_B;
        break;
    case ILCommandType::JMP:
    case ILCommandType::ADD_SP:
        std::cout << ' ' << cmd.m_A;
        break;
    case ILCommandType::CALL:
        std::cout << " r" << cmd.m_A << ", r" << cmd.m_B << ", r" << cmd.m_C << ", " << cmd.m_D;
        break;
    case ILCommandType::PRINT:
    case ILCommandType::RET:
        std::cout << " r" << cmd.m_A;
        break;
    case ILCommandType::RET_NIL:
        break;
    }
    std::cout << "  @" << cmd.m_location.m_line << ':' << cmd.m_location.m_column << '\n';
}

void dumpProgram(const TinaProgram& program)
{
    std::cout << "top_level_statements " << (program.m_hasTopLevelStatements ? "true" : "false") << "\nconstants\n";
    for (size_t index = 0; index < program.m_constVal.size(); ++index)
    {
        std::cout << "  const[" << index << "] = ";
        dumpConstant(program.m_constVal[index]);
        std::cout << '\n';
    }
    std::cout << "globals\n";
    for (size_t index = 0; index < program.m_globalNames.size(); ++index)
    {
        std::cout << "  global[" << index << "] = ";
        dumpString(program.m_globalNames[index]);
        std::cout << '\n';
    }
    std::cout << "entries\n";
    std::vector<std::pair<std::string, size_t>> entries(program.m_entries.begin(), program.m_entries.end());
    std::sort(entries.begin(), entries.end());
    for (const auto& entry : entries)
    {
        std::cout << "  ";
        dumpString(entry.first);
        std::cout << " = function[" << entry.second << "]\n";
    }
    for (size_t index = 0; index < program.m_functions.size(); ++index)
    {
        const TinaFunctionInfo& function = program.m_functions[index];
        const size_t end = index + 1 < program.m_functions.size() ? program.m_functions[index + 1].m_entryAddr
                                                               : program.m_cmdList.size();
        std::cout << "function[" << index << "] ";
        dumpString(function.m_name);
        std::cout << " pc=" << function.m_entryAddr << " args=" << function.m_argCount
                  << " slots=" << function.m_varCount << " registers=" << function.m_registerCount << '\n';
        for (size_t address = function.m_entryAddr; address < end; ++address)
        {
            std::cout << "  " << address << ' ';
            dumpInstruction(program, program.m_cmdList[address]);
        }
    }
}

void usage(std::ostream& out)
{
    out << "Usage:\n"
           "  TinaCli eval \"expression\"\n"
           "  TinaCli check file.tina\n"
           "  TinaCli compile file.tina     Print intermediate instructions\n"
           "  TinaCli compile file.tina -o file.tinac\n"
           "  TinaCli disasm file.tinac\n"
           "  TinaCli run file.tina|file.tinac [--entry function]\n";
}
}

int main(int argc, char* argv[])
{
    const std::string command = argc > 1 ? argv[1] : "";
    if (command == "--help" || command == "-h")
    {
        usage(std::cout);
        return 0;
    }

    const bool evaluate = command == "eval";
    const bool check = command == "check";
    const bool compile = command == "compile";
    const bool disassemble = command == "disasm";
    const bool run = command == "run";
    const bool namedEntry = run && argc == 5 && std::string(argv[3]) == "--entry";
    const bool writeBytecode = compile && argc == 5 && std::string(argv[3]) == "-o";
    if ((!evaluate && !check && !compile && !disassemble && !run) || (argc != 3 && !namedEntry && !writeBytecode))
    {
        usage(std::cerr);
        return 2;
    }

    const std::string sourceName = evaluate ? "<expression>" : argv[2];
    try
    {
        std::string source;
        if (evaluate)
            source = argv[2];
        else
        {
            std::ifstream input(argv[2], std::ios::binary);
            if (!input)
                throw std::runtime_error("could not open file");
            source.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
            if (input.bad())
                throw std::runtime_error("could not read file");
        }

        const bool readBytecode = disassemble ||
            (run && (isTinaBytecode(source) || std::filesystem::path(sourceName).extension() == ".tinac"));
        const TinaProgram program = readBytecode ? unserializeTinaProgram(source) : TinaCompiler().compile(source, evaluate);
        if (writeBytecode)
        {
            std::ofstream output(argv[4], std::ios::binary);
            if (!output)
                throw std::runtime_error("could not open bytecode output '" + std::string(argv[4]) + "'");
            serializeTinaProgram(program, output);
            output.close();
            if (!output)
                throw std::runtime_error("could not finish writing bytecode output '" + std::string(argv[4]) + "'");
        }
        else if (compile || disassemble)
            dumpProgram(program);
        if (evaluate || run)
        {
            const TinaVal result = TinaRunTime().execute(&program, namedEntry ? argv[4] : "");
            if (evaluate || result.m_type != TinaValType::NIL)
                std::cout << result.toStr() << '\n';
        }
        return 0;
    }
    catch (const TinaError& error)
    {
        std::cerr << sourceName << ':' << error.m_location.m_line << ':' << error.m_location.m_column
                  << ": error: " << error.what() << '\n';
        for (const auto& frame : error.m_callStack)
            std::cerr << "  at " << frame.first << " (" << sourceName << ':' << frame.second.m_line << ':'
                      << frame.second.m_column << ")\n";
        return 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << sourceName << ": error: " << error.what() << '\n';
        return 1;
    }
}
