#include "TinaParser.h"

namespace tzw
{
namespace
{
int precedence(TokenType type)
{
    switch (type)
    {
    case TokenType::TOKEN_TYPE_OP_ASSIGN:
    case TokenType::TOKEN_TYPE_OP_PLUS_ASSIGN:
    case TokenType::TOKEN_TYPE_OP_MINUS_ASSIGN:
    case TokenType::TOKEN_TYPE_OP_MULTIPLY_ASSIGN:
    case TokenType::TOKEN_TYPE_OP_DIVIDE_ASSIGN:
        return 1;
    case TokenType::TOKEN_TYPE_OP_OR:
        return 2;
    case TokenType::TOKEN_TYPE_OP_AND:
        return 3;
    case TokenType::TOKEN_TYPE_OP_EQUAL:
    case TokenType::TOKEN_TYPE_OP_NOT_EQUAL:
        return 4;
    case TokenType::TOKEN_TYPE_OP_LESS:
    case TokenType::TOKEN_TYPE_OP_LESS_OR_EQUAL:
    case TokenType::TOKEN_TYPE_OP_GREATER:
    case TokenType::TOKEN_TYPE_OP_GREATER_OR_EQUAL:
        return 5;
    case TokenType::TOKEN_TYPE_OP_PLUS:
    case TokenType::TOKEN_TYPE_OP_MINUS:
        return 6;
    case TokenType::TOKEN_TYPE_OP_MULTIPLY:
    case TokenType::TOKEN_TYPE_OP_DIVIDE:
        return 7;
    default:
        return 0;
    }
}
}

void TinaParser::parse(std::vector<TokenInfo> tokens, bool expressionOnly)
{
    m_root = nullptr;
    m_nodes.clear();
    m_tokenList = std::move(tokens);
	m_tokenPos = 0;
    m_groupDepth = 0;
    skipSeparators();
    Node root = createNode(TinaASTNodeType::SEQUENCE, current());
    if (expressionOnly)
    {
        root->m_children.push_back(parseExpression());
        finishStatement();
        expect(TokenType::TOKEN_TYPE_FINISHED, "expected a single expression");
        m_root = root;
        return;
    }
    while (current().m_tokenType != TokenType::TOKEN_TYPE_FINISHED)
    {
        if (current().m_tokenType == TokenType::TOKEN_TYPE_FUNCDEF)
            root->m_children.push_back(parseFunction());
        else
            root->m_children.push_back(parseStatement());
        skipSeparators();
	}
    m_root = root;
}

TinaASTNode* TinaParser::getRoot() const
{
	return m_root;
}

TinaParser::Node TinaParser::createNode(TinaASTNodeType type, const TokenInfo& op)
{
    m_nodes.push_back(std::make_unique<TinaASTNode>(type, op));
    return m_nodes.back().get();
}

TinaParser::Node TinaParser::parseStatement()
{
    skipNewlines();
    switch (current().m_tokenType)
	{
    case TokenType::TOKEN_TYPE_LEFT_BRACE:
        return parseBlock();
    case TokenType::TOKEN_TYPE_IF:
    case TokenType::TOKEN_TYPE_WHILE:
    {
        const TokenInfo& keyword = take();
        const TinaASTNodeType type = keyword.m_tokenType == TokenType::TOKEN_TYPE_IF ? TinaASTNodeType::IF : TinaASTNodeType::WHILE;
        Node node = createNode(type, keyword);
        skipNewlines();
        ++m_groupDepth;
        expect(TokenType::TOKEN_TYPE_LEFT_PARENTHESES, "expected '(' before condition");
        node->m_children.push_back(parseExpression());
        --m_groupDepth;
        expect(TokenType::TOKEN_TYPE_RIGHT_PARENTHESES, "expected ')' after condition");
        node->m_children.push_back(parseStatement());
        skipNewlines();
        if (node->m_type == TinaASTNodeType::IF && match(TokenType::TOKEN_TYPE_ELSE))
            node->m_children.push_back(parseStatement());
        return node;
	}
    case TokenType::TOKEN_TYPE_VAR:
        return parseDeclaration();
    case TokenType::TOKEN_TYPE_PRINT:
    case TokenType::TOKEN_TYPE_RETURN:
    {
        const TokenInfo& keyword = take();
        const TinaASTNodeType type = keyword.m_tokenType == TokenType::TOKEN_TYPE_PRINT ? TinaASTNodeType::PRINT : TinaASTNodeType::RETURN;
        Node node = createNode(type, keyword);
        if (type == TinaASTNodeType::PRINT || !atStatementEnd())
            node->m_children.push_back(parseExpression());
        finishStatement();
        return node;
    }
    case TokenType::TOKEN_TYPE_BREAK:
    case TokenType::TOKEN_TYPE_CONTINUE:
	{
        const TokenInfo& keyword = take();
        const TinaASTNodeType type = keyword.m_tokenType == TokenType::TOKEN_TYPE_BREAK ? TinaASTNodeType::BREAK : TinaASTNodeType::CONTINUE;
        Node node = createNode(type, keyword);
        finishStatement();
        return node;
    }
    case TokenType::TOKEN_TYPE_SEMICOLON:
        return createNode(TinaASTNodeType::SEQUENCE, take());
    default:
    {
        Node expression = parseExpression();
        finishStatement();
        return expression;
    }
	}
}

TinaParser::Node TinaParser::parseBlock()
{
    Node node = createNode(TinaASTNodeType::SEQUENCE, take());
    skipSeparators();
    while (current().m_tokenType != TokenType::TOKEN_TYPE_RIGHT_BRACE)
	{
        if (current().m_tokenType == TokenType::TOKEN_TYPE_FINISHED)
            throw TinaError(current().m_location, "expected '}' to close block");
        node->m_children.push_back(parseStatement());
        skipSeparators();
    }
    take();
    return node;
}

TinaParser::Node TinaParser::parseFunction()
{
    take();
    Node node = createNode(TinaASTNodeType::FUNC_DEF,
        expect(TokenType::TOKEN_TYPE_IDENTIFIER, "expected function name"));
    ++m_groupDepth;
    Node params = createNode(TinaASTNodeType::FUNC_PARAMETER_LIST,
        expect(TokenType::TOKEN_TYPE_LEFT_PARENTHESES, "expected '(' after function name"));
    if (current().m_tokenType != TokenType::TOKEN_TYPE_RIGHT_PARENTHESES)
    {
        do
		{
            params->m_children.push_back(createNode(TinaASTNodeType::BINDING,
                expect(TokenType::TOKEN_TYPE_IDENTIFIER, "expected parameter name")));
		}
        while (match(TokenType::TOKEN_TYPE_OP_COMMA));
	}
    --m_groupDepth;
    expect(TokenType::TOKEN_TYPE_RIGHT_PARENTHESES, "expected ')' after parameters");
    node->m_children.push_back(params);
    node->m_children.push_back(parseStatement());
    return node;
}

TinaParser::Node TinaParser::parseDeclaration()
{
    Node node = createNode(TinaASTNodeType::VAR_DECLARE, take());
    do
	{
        skipNewlines();
        Node binding = createNode(TinaASTNodeType::BINDING,
            expect(TokenType::TOKEN_TYPE_IDENTIFIER, "expected variable name after 'var'"));
        if (match(TokenType::TOKEN_TYPE_OP_ASSIGN))
        {
            skipNewlines();
            binding->m_children.push_back(parseExpression());
        }
        node->m_children.push_back(binding);
	}
    while (match(TokenType::TOKEN_TYPE_OP_COMMA));
    finishStatement();
    return node;
}

TinaParser::Node TinaParser::parseExpression(int minPrecedence)
{
    Node left = parseUnary();
    for (int level = precedence(current().m_tokenType); level >= minPrecedence; level = precedence(current().m_tokenType))
	{
        const TokenInfo& op = take();
        const bool assignment = level == precedence(TokenType::TOKEN_TYPE_OP_ASSIGN);
        if (assignment && !left->isLValue())
            throw TinaError(op.m_location, "expected a variable, array element or dereference on the left of assignment");

        Node node = createNode(TinaASTNodeType::BINARY, op);
        node->m_children.push_back(left);
        skipNewlines();
        node->m_children.push_back(parseExpression(assignment ? level : level + 1));
        left = node;
	}
    return left;
}

TinaParser::Node TinaParser::parseUnary()
{
    const TokenType type = current().m_tokenType;
    if (type == TokenType::TOKEN_TYPE_OP_MINUS || type == TokenType::TOKEN_TYPE_OP_NOT ||
        type == TokenType::TOKEN_TYPE_OP_ADDRESS_OF || type == TokenType::TOKEN_TYPE_OP_MULTIPLY)
	{
        Node node = createNode(TinaASTNodeType::UNARY, take());
        skipNewlines();
        const Node operand = parseUnary();
        if (type == TokenType::TOKEN_TYPE_OP_ADDRESS_OF && !operand->isLValue())
            throw TinaError(node->m_op.m_location, "expected a variable, array element or dereference after '&'");
        node->m_children.push_back(operand);
        return node;
	}
    return parsePostfix();
}

TinaParser::Node TinaParser::parsePostfix()
{
    Node base = parsePrimary();
    while (current().m_tokenType == TokenType::TOKEN_TYPE_LEFT_SQUARE_BRACKET || current().m_tokenType == TokenType::TOKEN_TYPE_LEFT_PARENTHESES)
    {
        const bool subscript = current().m_tokenType == TokenType::TOKEN_TYPE_LEFT_SQUARE_BRACKET;
        ++m_groupDepth;
        Node node = createNode(subscript ? TinaASTNodeType::INDEX : TinaASTNodeType::CALL, take());
        node->m_children.push_back(base);
        if (subscript)
		{
            node->m_children.push_back(parseExpression());
            --m_groupDepth;
            expect(TokenType::TOKEN_TYPE_RIGHT_SQUARE_BRACKET, "expected ']' after array index");
        }
        else
            parseArguments(*node, TokenType::TOKEN_TYPE_RIGHT_PARENTHESES);
        base = node;
	}
    return base;
}

TinaParser::Node TinaParser::parsePrimary()
{
    switch (current().m_tokenType)
	{
    case TokenType::TOKEN_TYPE_NUM:
    case TokenType::TOKEN_TYPE_STR:
    case TokenType::TOKEN_TYPE_IDENTIFIER:
    case TokenType::TOKEN_TYPE_TRUE:
    case TokenType::TOKEN_TYPE_FALSE:
        return createNode(TinaASTNodeType::LEAF, take());
    case TokenType::TOKEN_TYPE_LEFT_PARENTHESES:
    {
        ++m_groupDepth;
        take();
        Node expression = parseExpression();
        --m_groupDepth;
        expect(TokenType::TOKEN_TYPE_RIGHT_PARENTHESES, "expected ')' after expression");
        return expression;
    }
    case TokenType::TOKEN_TYPE_LEFT_SQUARE_BRACKET:
    {
        ++m_groupDepth;
        Node array = createNode(TinaASTNodeType::ARRAY, take());
        parseArguments(*array, TokenType::TOKEN_TYPE_RIGHT_SQUARE_BRACKET);
        return array;
    }
    default:
        throw TinaError(current().m_location, "expected expression");
	}
}

void TinaParser::parseArguments(TinaASTNode& node, TokenType closing)
{
    while (current().m_tokenType != closing)
	{
        node.m_children.push_back(parseExpression());
        if (!match(TokenType::TOKEN_TYPE_OP_COMMA))
            break;
	}
    --m_groupDepth;
    expect(closing, closing == TokenType::TOKEN_TYPE_RIGHT_PARENTHESES ? "expected ')' after arguments" : "expected ']' after array elements");
}

const TokenInfo& TinaParser::current() const
{
    return m_tokenList[m_tokenPos];
}

const TokenInfo& TinaParser::take()
{
    const TokenInfo& token = current();
    if (token.m_tokenType != TokenType::TOKEN_TYPE_FINISHED)
        ++m_tokenPos;
    if (m_groupDepth != 0)
        skipNewlines();
    return token;
}

bool TinaParser::match(TokenType type)
{
    if (current().m_tokenType != type)
        return false;
    take();
    return true;
}

const TokenInfo& TinaParser::expect(TokenType type, const char* message)
{
    if (current().m_tokenType != type)
        throw TinaError(current().m_location, message);
    return take();
}

bool TinaParser::atStatementEnd() const
{
    const TokenType type = current().m_tokenType;
    return type == TokenType::TOKEN_TYPE_FINISHED || type == TokenType::TOKEN_TYPE_RIGHT_BRACE ||
           type == TokenType::TOKEN_TYPE_SEMICOLON || type == TokenType::TOKEN_TYPE_NEWLINE;
}

void TinaParser::finishStatement()
{
    if (!atStatementEnd())
        throw TinaError(current().m_location, "expected a newline or ';' after statement");
    skipSeparators();
}

void TinaParser::skipNewlines()
{
    while (current().m_tokenType == TokenType::TOKEN_TYPE_NEWLINE)
        ++m_tokenPos;
}

void TinaParser::skipSeparators()
{
    while (current().m_tokenType == TokenType::TOKEN_TYPE_NEWLINE || current().m_tokenType == TokenType::TOKEN_TYPE_SEMICOLON)
        ++m_tokenPos;
}
}
