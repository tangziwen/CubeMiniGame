#include "Tina/TinaRunTime.h"

#include <fstream>
#include <iostream>
#include <iterator>

namespace
{
using namespace tzw;

const char* operatorName(TokenType token)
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
    default: return "?";
    }
}

void dumpLocation(const TinaProgram& program, const ILCmd& cmd)
{
    switch (cmd.m_targetKind)
    {
    case ILLocationKind::GLOBAL:
        std::cout << "global[" << cmd.m_B << "] /* " << program.m_globalNames.at(cmd.m_B) << " */";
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

void dumpProgram(const TinaProgram& program)
{
    constexpr const char* names[] = {
        "constant", "move", "load", "store", "check_location", "address_of", "clear_regs", "make_array",
        "negate", "not", "boolean", "binary", "jump", "jump_if_false", "jump_if_true", "add_sp",
        "call", "print", "return", "return_nil"
    };
    static_assert(sizeof(names) / sizeof(names[0]) == static_cast<size_t>(ILCommandType::RET_NIL) + 1);
    for (size_t index = 0; index < program.m_functions.size(); ++index)
    {
        const auto& function = program.m_functions[index];
        const auto end = index + 1 < program.m_functions.size() ? program.m_functions[index + 1].m_entryAddr
                                                               : program.m_cmdList.size();
        std::cout << function.m_name << " (" << function.m_argCount << " parameters)\n";
        for (size_t address = function.m_entryAddr; address < end; ++address)
        {
            const auto& cmd = program.m_cmdList[address];
            std::cout << "  " << address << ' ' << names[static_cast<size_t>(cmd.m_type)];
            if (cmd.m_type == ILCommandType::LOAD || cmd.m_type == ILCommandType::ADDRESS_OF)
            {
                std::cout << " r" << cmd.m_A << ", ";
                dumpLocation(program, cmd);
            }
            else if (cmd.m_type == ILCommandType::STORE || cmd.m_type == ILCommandType::CHECK_LOCATION)
            {
                std::cout << ' ';
                dumpLocation(program, cmd);
                if (cmd.m_type == ILCommandType::STORE)
                    std::cout << ", r" << cmd.m_A;
            }
            else if (cmd.m_type == ILCommandType::CLEAR_REGS)
                std::cout << " r" << cmd.m_A << ", " << cmd.m_B;
            else if (cmd.m_type == ILCommandType::RET || cmd.m_type == ILCommandType::PRINT)
                std::cout << " r" << cmd.m_A;
            else if (cmd.m_type == ILCommandType::LOAD_CONST)
                std::cout << " r" << cmd.m_A << ", const[" << cmd.m_B << ']';
            else if (cmd.m_type == ILCommandType::ADD_SP)
                std::cout << ' ' << cmd.m_A;
            else if (cmd.m_type == ILCommandType::MOV)
                std::cout << ' ' << (cmd.m_A == TINA_SP_REGISTER ? "SP" : "r" + std::to_string(cmd.m_A))
                          << ", " << (cmd.m_B == TINA_SP_REGISTER ? "SP" : "r" + std::to_string(cmd.m_B));
            else if (cmd.m_type != ILCommandType::RET_NIL)
                std::cout << ' ' << cmd.m_A << ' ' << cmd.m_B << ' ' << cmd.m_C << ' ' << cmd.m_D;
            if (cmd.m_type == ILCommandType::BINARY)
                std::cout << ' ' << operatorName(cmd.m_binaryOp);
            else if (cmd.m_type == ILCommandType::LOAD_CONST)
                std::cout << " (" << program.m_constVal[cmd.m_B].toStr() << ')';
            std::cout << "  @" << cmd.m_location.m_line << ':' << cmd.m_location.m_column << '\n';
        }
    }
}

void usage(std::ostream& out)
{
    out << "Usage:\n"
           "  TinaCli eval \"expression\"\n"
           "  TinaCli check file.tina\n"
           "  TinaCli compile file.tina     Print intermediate instructions\n"
           "  TinaCli run file.tina [--entry function]\n";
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
    const bool run = command == "run";
    const bool namedEntry = run && argc == 5 && std::string(argv[3]) == "--entry";
    if ((!evaluate && !check && !compile && !run) || (argc != 3 && !namedEntry))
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

        TinaCompiler compiler;
        const auto program = compiler.compile(source, evaluate);
        if (compile)
            dumpProgram(program);
        if (evaluate || run)
        {
            const auto result = TinaRunTime().execute(&program, namedEntry ? argv[4] : "");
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
