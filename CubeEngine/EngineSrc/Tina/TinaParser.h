#pragma once
#include "TinaTokenizer.h"
#include <memory>

namespace tzw
{
enum class TinaASTNodeType
{
    SEQUENCE, FUNC_DEF, FUNC_PARAMETER_LIST, VAR_DECLARE, BINDING, IF, WHILE, BREAK, CONTINUE, RETURN, PRINT,
    BINARY, UNARY, CALL, INDEX, ARRAY, LEAF
};

struct TinaASTNode
{
    TinaASTNode(TinaASTNodeType type, const TokenInfo& op) : m_type(type), m_op(op) {}

    bool isLValue() const
    {
        return m_type == TinaASTNodeType::INDEX ||
               (m_type == TinaASTNodeType::LEAF && m_op.m_tokenType == TokenType::TOKEN_TYPE_IDENTIFIER) ||
               (m_type == TinaASTNodeType::UNARY && m_op.m_tokenType == TokenType::TOKEN_TYPE_OP_MULTIPLY);
    }

	TinaASTNodeType m_type;
	TokenInfo m_op;
    std::vector<TinaASTNode*> m_children;
};

/*
 * EBNF
 *
 * script           = { separator }, { (function_def | statement), { separator } }, EOF ;
 * expression_input = { separator }, expression, { separator }, EOF ;
 * separator        = NEWLINE | ";" ;
 * terminator       = separator, { separator } | ? lookahead is "}" or EOF ? ;
 *
 * function_def     = "function", IDENTIFIER, "(", [ parameters ], ")", statement ;
 * parameters       = IDENTIFIER, { ",", IDENTIFIER } ;
 * block            = "{", { separator }, { statement, { separator } }, "}" ;
 * statement        = block
 *                  | "if", "(", expression, ")", statement, [ "else", statement ]
 *                  | "while", "(", expression, ")", statement
 *                  | "var", binding, { ",", binding }, terminator
 *                  | "print", expression, terminator
 *                  | "return", [ expression ], terminator
 *                  | ("break" | "continue"), terminator
 *                  | expression, terminator
 *                  | ";" ;
 * binding          = IDENTIFIER, [ "=", expression ] ;
 *
 * expression       = assignment ;
 * assignment       = logical_or, [ assignment_op, assignment ] ;
 * assignment_op    = "=" | "+=" | "-=" | "*=" | "/=" ;
 * logical_or       = logical_and, { "or", logical_and } ;
 * logical_and      = equality, { "and", equality } ;
 * equality         = comparison, { ("==" | "!="), comparison } ;
 * comparison       = sum, { ("<" | "<=" | ">" | ">="), sum } ;
 * sum              = product, { ("+" | "-"), product } ;
 * product          = unary, { ("*" | "/"), unary } ;
 * unary            = ("-" | "!" | "&" | "*"), unary | postfix ;
 * postfix          = primary, { ("(", [ arguments ], ")") | ("[", expression, "]") } ;
 * primary          = NUMBER | STRING | IDENTIFIER | "true" | "false"
 *                  | "(", expression, ")" | "[", [ arguments ], "]" ;
 * arguments        = expression, { ",", expression }, [ "," ] ;
 *
 * The parser skips newlines inside parentheses and brackets, after operators,
 * and after "var" or a binding comma. It also accepts newlines between "if" or
 * "while" and the opening parenthesis, between a header and its body, and
 * before "else". An "else" belongs to the nearest unmatched "if".
 * Assignment targets and operands of "&" are identifiers, indexed expressions or dereferences.
 */
class TinaParser
{
public:
    void parse(std::vector<TokenInfo> tokens, bool expressionOnly = false);
    // The parser owns the tree until the next parse.
    TinaASTNode* getRoot() const;

private:
    using Node = TinaASTNode*;
    Node createNode(TinaASTNodeType type, const TokenInfo& op);
    Node parseStatement();
    Node parseBlock();
    Node parseFunction();
    Node parseDeclaration();
    Node parseExpression(int minPrecedence = 1);
    Node parseUnary();
    Node parsePostfix();
    Node parsePrimary();
    void parseArguments(TinaASTNode& node, TokenType closing);

    const TokenInfo& current() const;
    const TokenInfo& take();
    bool match(TokenType type);
    const TokenInfo& expect(TokenType type, const char* message);
    bool atStatementEnd() const;
    void finishStatement();
    void skipNewlines();
    void skipSeparators();

    std::vector<std::unique_ptr<TinaASTNode>> m_nodes;
    TinaASTNode* m_root = nullptr;
	std::vector<TokenInfo> m_tokenList;
	size_t m_tokenPos = 0;
    size_t m_groupDepth = 0;
};
}
