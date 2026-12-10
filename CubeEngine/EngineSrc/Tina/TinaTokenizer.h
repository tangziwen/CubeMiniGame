#pragma once
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace tzw
{
struct TinaSourceLocation
{
    size_t m_line = 1;
    size_t m_column = 1;
};

class TinaError : public std::runtime_error
{
public:
    TinaError(TinaSourceLocation location, const std::string& message)
        : std::runtime_error(message), m_location(location)
    {
    }

    TinaSourceLocation m_location;
    std::vector<std::pair<std::string, TinaSourceLocation>> m_callStack;
};

enum class TokenType
{
	TOKEN_TYPE_FINISHED,
    TOKEN_TYPE_NEWLINE,
	TOKEN_TYPE_NUM,
	TOKEN_TYPE_STR,
	TOKEN_TYPE_IDENTIFIER,
	TOKEN_TYPE_LEFT_BRACE,
	TOKEN_TYPE_RIGHT_BRACE,
	TOKEN_TYPE_LEFT_SQUARE_BRACKET,
	TOKEN_TYPE_RIGHT_SQUARE_BRACKET,
	TOKEN_TYPE_LEFT_PARENTHESES,
	TOKEN_TYPE_RIGHT_PARENTHESES,
	TOKEN_TYPE_SEMICOLON,
	TOKEN_TYPE_OP_COMMA,
	TOKEN_TYPE_PRINT,
	TOKEN_TYPE_FUNCDEF,
	TOKEN_TYPE_RETURN,
	TOKEN_TYPE_IF,
	TOKEN_TYPE_ELSE,
	TOKEN_TYPE_WHILE,
	TOKEN_TYPE_BREAK,
	TOKEN_TYPE_CONTINUE,
    TOKEN_TYPE_VAR,
    TOKEN_TYPE_TRUE,
    TOKEN_TYPE_FALSE,
    TOKEN_TYPE_OP_AND,
    TOKEN_TYPE_OP_OR,
	TOKEN_TYPE_OP_PLUS,
	TOKEN_TYPE_OP_MINUS,
	TOKEN_TYPE_OP_MULTIPLY,
	TOKEN_TYPE_OP_DIVIDE,
	TOKEN_TYPE_OP_ASSIGN,
    TOKEN_TYPE_OP_PLUS_ASSIGN,
    TOKEN_TYPE_OP_MINUS_ASSIGN,
    TOKEN_TYPE_OP_MULTIPLY_ASSIGN,
    TOKEN_TYPE_OP_DIVIDE_ASSIGN,
	TOKEN_TYPE_OP_NOT,
	TOKEN_TYPE_OP_EQUAL,
	TOKEN_TYPE_OP_NOT_EQUAL,
	TOKEN_TYPE_OP_LESS,
	TOKEN_TYPE_OP_LESS_OR_EQUAL,
	TOKEN_TYPE_OP_GREATER,
	TOKEN_TYPE_OP_GREATER_OR_EQUAL,
    TOKEN_TYPE_OP_ADDRESS_OF,
};

struct TokenInfo
{
    TokenType m_tokenType;
    TinaSourceLocation m_location;
	std::string m_tokenValue;
};

class TinaTokenizer
{
public:
    void loadStr(const std::string& source);
    std::vector<TokenInfo> getTokenList() const;

private:
    std::string m_source;
};
}
