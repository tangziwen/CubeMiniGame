
#pragma once
#include "TinaValue.h"
#include <unordered_map>

namespace tzw
{
struct TinaASTNode;

inline constexpr size_t TINA_SP_REGISTER = static_cast<size_t>(-1);

enum class ILLocationKind { GLOBAL, LOCAL, ELEMENT, INDIRECT, NONE }; // LOCAL uses SP - B

// Operands name registers unless the instruction specifies another kind of slot.
enum class ILCommandType
{
    LOAD_CONST,       // A = constant[B]
    MOV,              // A = register[B]. A and B also accept TINA_SP_REGISTER
    LOAD,             // A = value at location (kind, B, C)
    STORE,            // Location (kind, B, C) = register[A]
    CHECK_LOCATION,   // Check that a direct location (kind, B, C) exists
    ADDRESS_OF,       // A = reference to location (kind, B, C)
    DEREF,            // Validate the reference in register A before accessing its target
    MAKE_ARRAY,       // A = array of C values starting at register B
    NEG,              // A = -register[B]
    NOT,              // A = !register[B]
    BOOL,             // A = register[B], which must be a Boolean
    BINARY,           // A = B op C, with the operator stored in m_binaryOp
    JMP,              // Set the program counter to absolute address A
    JMP_IF_FALSE,     // Jump to absolute address B if register A is false
    JMP_IF_TRUE,      // Jump to absolute address B if register A is true
    ADD_SP,           // Reserve A data stack slots
    RESTORE_SP,       // Set SP to the current frame's stack base
    CALL,             // Pass D arguments from register C to the reserved slots, call B, return to A
    PRINT,            // Output register A
    RET,              // Return register A
    RET_NIL           // Return nil
};

struct ILCmd
{
	ILCommandType m_type;
    TinaSourceLocation m_location;
    size_t m_A = 0;
    size_t m_B = 0;
    size_t m_C = 0;
    size_t m_D = 0;
    TokenType m_binaryOp = TokenType::TOKEN_TYPE_FINISHED;
    ILLocationKind m_targetKind = ILLocationKind::NONE;
};

struct TinaFunctionInfo
{
    std::string m_name;
    size_t m_entryAddr = 0;
    size_t m_argCount = 0;
    size_t m_varCount = 0;
    size_t m_registerCount = 0;
};

struct TinaProgram
{
    std::vector<TinaVal> m_constVal;
    std::vector<std::string> m_strLiteral;
    std::vector<ILCmd> m_cmdList;
    std::vector<TinaFunctionInfo> m_functions;
    std::unordered_map<std::string, size_t> m_entries;
    bool m_hasTopLevelStatements = false;
};

class TinaCompiler
{
public:
    TinaProgram compile(const std::string& source, bool expressionOnly = false);
    TinaProgram gen(const TinaASTNode* astRoot);

private:
    struct LValue
    {
        using Kind = ILLocationKind;
        Kind m_kind;
        size_t m_operand;
        size_t m_indexRegister = 0;
    };

    struct Loop
    {
        size_t m_start;
        std::vector<size_t> m_breaks;
    };

    static constexpr size_t INVALID_REGISTER = static_cast<size_t>(-1);

    void beginFunction(TinaFunctionInfo& function);
    bool isTopLevel() const;
    size_t compileStatement(const TinaASTNode& node);
    size_t compileExpression(const TinaASTNode& node);
    size_t compileBinary(const TinaASTNode& node);
    size_t compileValues(const TinaASTNode& node, size_t first);
    LValue lvalue(const TinaASTNode& node);
    size_t addressOf(LValue target, TinaSourceLocation location);
    size_t load(LValue target, TinaSourceLocation location);
    void store(LValue target, size_t value, TinaSourceLocation location);
    void emitAccess(ILCommandType command, LValue target, size_t valueRegister, TinaSourceLocation location);
    size_t constant(TinaVal value, TinaSourceLocation location);
    size_t globalAddress(const std::string& name);
    size_t newRegister();
    void emitReturn(size_t value, TinaSourceLocation location);
    size_t emit(ILCmd command);

    TinaProgram m_program;
    TinaFunctionInfo* m_function = nullptr;
    std::unordered_map<std::string, size_t> m_globals;
    std::unordered_map<std::string, size_t> m_locals;
    std::vector<Loop> m_loops;
};
}
