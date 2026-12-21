#include "TinaTokenizer.h"

#include <cctype>
#include <unordered_map>

namespace tzw
{
namespace
{
bool isDigit(char ch)
{
    return ch >= '0' && ch <= '9';
}

bool isLetter(char ch)
{
    return std::isalpha(static_cast<unsigned char>(ch)) || ch == '_';
}
}

void TinaTokenizer::loadStr(const std::string& source)
{
    m_source = source;
}

std::vector<TokenInfo> TinaTokenizer::getTokenList() const
{
    static const std::unordered_map<std::string, TokenType> keywords = {
        {"print", TokenType::TOKEN_TYPE_PRINT}, {"function", TokenType::TOKEN_TYPE_FUNCDEF}, {"return", TokenType::TOKEN_TYPE_RETURN},
        {"if", TokenType::TOKEN_TYPE_IF}, {"else", TokenType::TOKEN_TYPE_ELSE}, {"while", TokenType::TOKEN_TYPE_WHILE},
        {"break", TokenType::TOKEN_TYPE_BREAK}, {"continue", TokenType::TOKEN_TYPE_CONTINUE}, {"var", TokenType::TOKEN_TYPE_VAR},
        {"true", TokenType::TOKEN_TYPE_TRUE}, {"false", TokenType::TOKEN_TYPE_FALSE}, {"and", TokenType::TOKEN_TYPE_OP_AND}, {"or", TokenType::TOKEN_TYPE_OP_OR}
    };

    std::vector<TokenInfo> tokens;
    TinaSourceLocation location;
    size_t position = m_source.substr(0, 3) == "\xef\xbb\xbf" ? 3 : 0;
    auto peek = [&](size_t offset = 0)
    {
        return position + offset < m_source.size() ? m_source[position + offset] : '\0';
    };
    auto advance = [&]()
    {
        ++position;
        ++location.m_column;
    };
    auto newline = [&](bool record = true)
    {
        if (record)
            tokens.push_back({TokenType::TOKEN_TYPE_NEWLINE, location, {}});
        if (peek() == '\r' && peek(1) == '\n')
            ++position;
        ++position;
        ++location.m_line;
        location.m_column = 1;
    };

    while (position < m_source.size())
	{
        const TinaSourceLocation start = location;
        const size_t begin = position;
        const char ch = peek();
        if (ch == '\r' || ch == '\n')
        {
            newline();
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(ch)))
        {
            advance();
            continue;
        }
        if (ch == '/' && peek(1) == '/')
        {
            while (position < m_source.size() && peek() != '\r' && peek() != '\n')
                advance();
            continue;
        }
        if (ch == '/' && peek(1) == '*')
        {
            advance();
            advance();
            while (peek() != '*' || peek(1) != '/')
            {
                if (position == m_source.size())
                    throw TinaError(start, "unterminated block comment");
                if (peek() == '\r' || peek() == '\n')
                    newline();
                else
                    advance();
            }
            advance();
            advance();
            continue;
        }
        if (isLetter(ch))
        {
            do
            {
                advance();
            }
            while (isLetter(peek()) || isDigit(peek()));
            const std::string word = m_source.substr(begin, position - begin);
            const auto keyword = keywords.find(word);
            tokens.push_back({keyword == keywords.end() ? TokenType::TOKEN_TYPE_IDENTIFIER : keyword->second,
                              start, word});
            continue;
        }
        if (isDigit(ch) || (ch == '.' && isDigit(peek(1))))
        {
            while (isDigit(peek()))
                advance();
            if (peek() == '.')
            {
                advance();
                while (isDigit(peek()))
                    advance();
            }
            if (peek() == 'e' || peek() == 'E')
            {
                advance();
                if (peek() == '+' || peek() == '-')
                    advance();
                if (!isDigit(peek()))
                    throw TinaError(start, "expected digits in number exponent");
                while (isDigit(peek()))
                    advance();
            }
            tokens.push_back({TokenType::TOKEN_TYPE_NUM, start, m_source.substr(begin, position - begin)});
            continue;
        }
        if (ch == '"')
        {
            advance();
            const size_t startString = position;
            while (peek() != '"')
            {
                if (position == m_source.size())
                    throw TinaError(start, "unterminated string");
                if (peek() == '\r' || peek() == '\n')
                    newline(false);
                else
                    advance();
            }
            tokens.push_back({TokenType::TOKEN_TYPE_STR, start, m_source.substr(startString, position - startString)});
            advance();
            continue;
        }

        advance();
        const auto op = [&](TokenType single, TokenType compound)
        {
            if (peek() != '=')
                return single;
            advance();
            return compound;
        };
        TokenType type;
        switch (ch)
        {
        case '{': type = TokenType::TOKEN_TYPE_LEFT_BRACE; break;
        case '}': type = TokenType::TOKEN_TYPE_RIGHT_BRACE; break;
        case '[': type = TokenType::TOKEN_TYPE_LEFT_SQUARE_BRACKET; break;
        case ']': type = TokenType::TOKEN_TYPE_RIGHT_SQUARE_BRACKET; break;
        case '(': type = TokenType::TOKEN_TYPE_LEFT_PARENTHESES; break;
        case ')': type = TokenType::TOKEN_TYPE_RIGHT_PARENTHESES; break;
        case ';': type = TokenType::TOKEN_TYPE_SEMICOLON; break;
        case ',': type = TokenType::TOKEN_TYPE_OP_COMMA; break;
        case '+': type = op(TokenType::TOKEN_TYPE_OP_PLUS, TokenType::TOKEN_TYPE_OP_PLUS_ASSIGN); break;
        case '-': type = op(TokenType::TOKEN_TYPE_OP_MINUS, TokenType::TOKEN_TYPE_OP_MINUS_ASSIGN); break;
        case '*': type = op(TokenType::TOKEN_TYPE_OP_MULTIPLY, TokenType::TOKEN_TYPE_OP_MULTIPLY_ASSIGN); break;
        case '&': type = TokenType::TOKEN_TYPE_OP_ADDRESS_OF; break;
        case '/': type = op(TokenType::TOKEN_TYPE_OP_DIVIDE, TokenType::TOKEN_TYPE_OP_DIVIDE_ASSIGN); break;
        case '=': type = op(TokenType::TOKEN_TYPE_OP_ASSIGN, TokenType::TOKEN_TYPE_OP_EQUAL); break;
        case '!': type = op(TokenType::TOKEN_TYPE_OP_NOT, TokenType::TOKEN_TYPE_OP_NOT_EQUAL); break;
        case '<': type = op(TokenType::TOKEN_TYPE_OP_LESS, TokenType::TOKEN_TYPE_OP_LESS_OR_EQUAL); break;
        case '>': type = op(TokenType::TOKEN_TYPE_OP_GREATER, TokenType::TOKEN_TYPE_OP_GREATER_OR_EQUAL); break;
        default: throw TinaError(start, "unexpected character");
        }
        tokens.push_back({type, start, m_source.substr(begin, position - begin)});
    }
    tokens.push_back({TokenType::TOKEN_TYPE_FINISHED, location, {}});
    return tokens;
}
}
