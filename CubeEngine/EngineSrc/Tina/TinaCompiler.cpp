#include "TinaCompiler.h"
#include "TinaParser.h"

#include <algorithm>

namespace tzw
{
namespace
{
TokenType compoundOperation(TokenType token)
{
    switch (token)
    {
    case TokenType::TOKEN_TYPE_OP_PLUS_ASSIGN: return TokenType::TOKEN_TYPE_OP_PLUS;
    case TokenType::TOKEN_TYPE_OP_MINUS_ASSIGN: return TokenType::TOKEN_TYPE_OP_MINUS;
    case TokenType::TOKEN_TYPE_OP_MULTIPLY_ASSIGN: return TokenType::TOKEN_TYPE_OP_MULTIPLY;
    case TokenType::TOKEN_TYPE_OP_DIVIDE_ASSIGN: return TokenType::TOKEN_TYPE_OP_DIVIDE;
    default: return TokenType::TOKEN_TYPE_FINISHED;
    }
}
}

TinaProgram TinaCompiler::compile(const std::string& source, bool expressionOnly)
{
    TinaTokenizer tokenizer;
    TinaParser parser;
    tokenizer.loadStr(source);
    parser.parse(tokenizer.getTokenList(), expressionOnly);
    return gen(parser.getRoot());
}

TinaProgram TinaCompiler::gen(const TinaASTNode* astRoot)
{
    if (!astRoot)
        throw TinaError({}, "missing Tina syntax tree");
    const auto& root = *astRoot;
    m_program = {};
    m_globals.clear();
    m_program.m_functions.emplace_back();
    m_program.m_functions.front().m_name = "<top level>";
    for (const auto& node : root.m_children)
	{
        if (node->m_type != TinaASTNodeType::FUNC_DEF)
            continue;
        const auto& name = node->m_op.m_tokenValue;
        if (!m_program.m_entries.emplace(name, m_program.m_functions.size()).second)
            throw TinaError(node->m_op.m_location, "duplicate function '" + name + "'");
        m_program.m_functions.emplace_back();
        m_program.m_functions.back().m_name = name;
        globalSlot(name);
	}

    beginFunction(m_program.m_functions.front());
    size_t result = INVALID_REGISTER;
    const auto lastStatement = std::find_if(root.m_children.rbegin(), root.m_children.rend(),
        [](const auto* node) { return node->m_type != TinaASTNodeType::FUNC_DEF; });
    for (const auto& node : root.m_children)
    {
        if (node->m_type != TinaASTNodeType::FUNC_DEF)
        {
            m_program.m_hasTopLevelStatements = true;
            result = compileStatement(*node, node == *lastStatement);
        }
	}
    emitReturn(result, root.m_op.m_location);

    for (const auto& node : root.m_children)
    {
        if (node->m_type != TinaASTNodeType::FUNC_DEF)
            continue;
        beginFunction(m_program.m_functions[m_program.m_entries.at(node->m_op.m_tokenValue)]);
        const auto& parameters = node->m_children[0]->m_children;
        m_function->m_argCount = parameters.size();
        for (const auto& parameter : parameters)
        {
            if (!m_locals.emplace(parameter->m_op.m_tokenValue, m_function->m_varCount).second)
                throw TinaError(parameter->m_op.m_location, "duplicate parameter '" + parameter->m_op.m_tokenValue + "'");
            ++m_function->m_varCount;
        }
        compileStatement(*node->m_children[1]);
        const auto frameSize = m_function->m_varCount;
        // Lower frame slot indices after all parameters and locals have been assigned slots.
        for (size_t address = m_function->m_entryAddr; address < m_program.m_cmdList.size(); ++address)
        {
            auto& command = m_program.m_cmdList[address];
            if (command.m_targetKind == ILLocationKind::LOCAL)
                command.m_B = frameSize - command.m_B;
        }
        emitReturn(INVALID_REGISTER, node->m_op.m_location);
    }
    m_function = nullptr;
    return std::move(m_program);
}

void TinaCompiler::beginFunction(TinaFunctionInfo& function)
{
    m_function = &function;
    function.m_entryAddr = m_program.m_cmdList.size();
    m_locals.clear();
    m_loops.clear();
}

bool TinaCompiler::isTopLevel() const
{
    return m_function == &m_program.m_functions.front();
}

size_t TinaCompiler::compileStatement(const TinaASTNode& node, bool keepResult)
{
    const auto location = node.m_op.m_location;
    const auto first = m_function->m_registerCount;
    switch (node.m_type)
	{
    case TinaASTNodeType::SEQUENCE:
    {
        size_t result = INVALID_REGISTER;
        for (const auto& child : node.m_children)
            result = compileStatement(*child, keepResult && child == node.m_children.back());
        return result;
	}
    case TinaASTNodeType::VAR_DECLARE:
        for (const auto& binding : node.m_children)
        {
            const auto& name = binding->m_op.m_tokenValue;
            const auto bindingLocation = binding->m_op.m_location;
            const auto start = m_function->m_registerCount;
            if (isTopLevel())
            {
                const auto address = globalSlot(name);
                if (!binding->m_children.empty())
                    store({LValue::Kind::GLOBAL, address}, compileExpression(*binding->m_children[0]), bindingLocation);
            }
            else
            {
                const auto value = binding->m_children.empty() ? constant({}, bindingLocation)
                                                               : compileExpression(*binding->m_children[0]);
                const auto slot = m_function->m_varCount++;
                m_locals[name] = slot;
                store({LValue::Kind::LOCAL, slot}, value, bindingLocation);
            }
            clearTemporaries(start, bindingLocation);
        }
        break;
    case TinaASTNodeType::IF:
	{
        const auto condition = compileCondition(*node.m_children[0], location);
        const auto branch = emit({ILCommandType::JMP_IF_FALSE, location, condition});
        compileStatement(*node.m_children[1]);
        if (node.m_children.size() == 3)
		{
            const auto end = emit({ILCommandType::JMP, location});
            m_program.m_cmdList[branch].m_B = m_program.m_cmdList.size();
            compileStatement(*node.m_children[2]);
            m_program.m_cmdList[end].m_A = m_program.m_cmdList.size();
        }
        else
            m_program.m_cmdList[branch].m_B = m_program.m_cmdList.size();
        break;
    }
    case TinaASTNodeType::WHILE:
    {
        const auto start = m_program.m_cmdList.size();
        const auto condition = compileCondition(*node.m_children[0], location);
        const auto branch = emit({ILCommandType::JMP_IF_FALSE, location, condition});
        m_loops.push_back({start, {}});
        compileStatement(*node.m_children[1]);
        emit({ILCommandType::JMP, location, start});
        const auto end = m_program.m_cmdList.size();
        m_program.m_cmdList[branch].m_B = end;
        for (const auto index : m_loops.back().m_breaks)
            m_program.m_cmdList[index].m_A = end;
        m_loops.pop_back();
        break;
    }
    case TinaASTNodeType::BREAK:
        if (m_loops.empty())
            throw TinaError(location, "'break' requires an enclosing loop");
        m_loops.back().m_breaks.push_back(emit({ILCommandType::JMP, location}));
        break;
    case TinaASTNodeType::CONTINUE:
        if (m_loops.empty())
            throw TinaError(location, "'continue' requires an enclosing loop");
        emit({ILCommandType::JMP, location, m_loops.back().m_start});
        break;
    case TinaASTNodeType::RETURN:
        emitReturn(node.m_children.empty() ? INVALID_REGISTER : compileExpression(*node.m_children[0]), location);
        break;
    case TinaASTNodeType::PRINT:
        emit({ILCommandType::PRINT, location, compileExpression(*node.m_children[0])});
        clearTemporaries(first, location);
        break;
    default:
    {
        const auto result = compileExpression(node);
        if (keepResult)
            return result;
        clearTemporaries(first, location);
        break;
    }
    }
    return INVALID_REGISTER;
}

void TinaCompiler::clearTemporaries(size_t first, TinaSourceLocation location)
{
    const auto count = m_function->m_registerCount - first;
    if (count)
        emit({ILCommandType::CLEAR_REGS, location, first, count});
}

size_t TinaCompiler::compileCondition(const TinaASTNode& node, TinaSourceLocation location)
{
    const auto result = newRegister();
    const auto first = m_function->m_registerCount;
    const auto value = compileExpression(node);
    emit({ILCommandType::BOOL, location, result, value});
    clearTemporaries(first, node.m_op.m_location);
    return result;
}

size_t TinaCompiler::compileExpression(const TinaASTNode& node)
{
    const auto location = node.m_op.m_location;
    switch (node.m_type)
    {
    case TinaASTNodeType::LEAF:
        switch (node.m_op.m_tokenType)
        {
        case TokenType::TOKEN_TYPE_NUM: return constant(valReadNumber(node.m_op.m_tokenValue, location), location);
        case TokenType::TOKEN_TYPE_STR: return constant(node.m_op.m_tokenValue, location);
        case TokenType::TOKEN_TYPE_TRUE: return constant(true, location);
        case TokenType::TOKEN_TYPE_FALSE: return constant(false, location);
        default: return load(lvalue(node), location);
        }
    case TinaASTNodeType::UNARY:
    {
        const auto& child = *node.m_children[0];
        if (node.m_op.m_tokenType == TokenType::TOKEN_TYPE_OP_ADDRESS_OF)
        {
            const auto target = lvalue(child);
            return addressOf(target, target.m_kind == LValue::Kind::INDIRECT ? child.m_op.m_location : location);
        }
        if (node.m_op.m_tokenType == TokenType::TOKEN_TYPE_OP_MULTIPLY)
            return load(lvalue(node), location);
        if (node.m_op.m_tokenType == TokenType::TOKEN_TYPE_OP_MINUS && child.m_type == TinaASTNodeType::LEAF &&
            child.m_op.m_tokenType == TokenType::TOKEN_TYPE_NUM)
            return constant(valReadNumber('-' + child.m_op.m_tokenValue, location), location);
        const auto value = compileExpression(child);
        const auto result = newRegister();
        emit({node.m_op.m_tokenType == TokenType::TOKEN_TYPE_OP_MINUS ? ILCommandType::NEG : ILCommandType::NOT,
              location, result, value});
        return result;
    }
    case TinaASTNodeType::BINARY:
        return compileBinary(node);
    case TinaASTNodeType::INDEX:
        return load(lvalue(node), location);
    case TinaASTNodeType::ARRAY:
    {
        const auto elements = compileValues(node, 0);
        const auto result = newRegister();
        emit({ILCommandType::MAKE_ARRAY, location, result, elements, node.m_children.size()});
        return result;
    }
    case TinaASTNodeType::CALL:
    {
        const auto callee = compileExpression(*node.m_children[0]);
        const auto arguments = compileValues(node, 1);
        const auto result = newRegister();
        const auto argCount = node.m_children.size() - 1;
        emit({ILCommandType::CALL, location, result, callee, arguments, argCount});
        return result;
    }
    default:
        throw TinaError(location, "expected expression");
    }
}

size_t TinaCompiler::compileBinary(const TinaASTNode& node)
{
    const auto op = node.m_op.m_tokenType;
    const auto location = node.m_op.m_location;
    const auto compound = compoundOperation(op);
    if (op == TokenType::TOKEN_TYPE_OP_ASSIGN || compound != TokenType::TOKEN_TYPE_FINISHED)
    {
        const auto target = lvalue(*node.m_children[0]);
        if (op == TokenType::TOKEN_TYPE_OP_ASSIGN)
        {
            if (target.m_kind == LValue::Kind::ELEMENT)
                emitAccess(ILCommandType::CHECK_LOCATION, target, 0, location);
            else if (target.m_kind == LValue::Kind::INDIRECT || (target.m_kind == LValue::Kind::GLOBAL && !isTopLevel()))
                emitAccess(ILCommandType::CHECK_LOCATION, target, 0, node.m_children[0]->m_op.m_location);
            const auto right = compileExpression(*node.m_children[1]);
            store(target, right, location);
            return right;
        }
        const auto oldValue = load(target, target.m_kind == LValue::Kind::INDIRECT ? node.m_children[0]->m_op.m_location : location);
        const auto right = compileExpression(*node.m_children[1]);
        const auto result = newRegister();
        emit({ILCommandType::BINARY, location, result, oldValue, right, 0, compound});
        store(target, result, location);
        return result;
    }

    const auto left = compileExpression(*node.m_children[0]);
    const auto result = newRegister();
    if (op == TokenType::TOKEN_TYPE_OP_AND || op == TokenType::TOKEN_TYPE_OP_OR)
    {
        emit({ILCommandType::MOV, location, result, left});
        const auto skip = emit({op == TokenType::TOKEN_TYPE_OP_AND ? ILCommandType::JMP_IF_FALSE : ILCommandType::JMP_IF_TRUE,
                               location, left});
        const auto right = compileExpression(*node.m_children[1]);
        emit({ILCommandType::BOOL, location, result, right});
        m_program.m_cmdList[skip].m_B = m_program.m_cmdList.size();
	}
    else
	{
        const auto right = compileExpression(*node.m_children[1]);
        emit({ILCommandType::BINARY, location, result, left, right, 0, op});
	}
    return result;
}

size_t TinaCompiler::compileValues(const TinaASTNode& node, size_t first)
{
    const auto start = m_function->m_registerCount;
    m_function->m_registerCount += node.m_children.size() - first;
    for (size_t index = first; index < node.m_children.size(); ++index)
	{
        const auto& value = *node.m_children[index];
        emit({ILCommandType::MOV, value.m_op.m_location, start + index - first, compileExpression(value)});
    }
    return start;
}

TinaCompiler::LValue TinaCompiler::lvalue(const TinaASTNode& node)
{
    if (!node.isLValue())
        throw TinaError(node.m_op.m_location, "expected an addressable expression");
    if (node.m_type == TinaASTNodeType::UNARY)
    {
        const auto reference = compileExpression(*node.m_children[0]);
        return {LValue::Kind::INDIRECT, reference};
    }
    if (node.m_type == TinaASTNodeType::INDEX)
    {
        const auto array = compileExpression(*node.m_children[0]);
        const auto index = compileExpression(*node.m_children[1]);
        return {LValue::Kind::ELEMENT, array, index};
    }
    const auto local = m_locals.find(node.m_op.m_tokenValue);
    if (local != m_locals.end())
        return {LValue::Kind::LOCAL, local->second};
    return {LValue::Kind::GLOBAL, globalSlot(node.m_op.m_tokenValue)};
}

size_t TinaCompiler::addressOf(LValue target, TinaSourceLocation location)
{
    if (target.m_kind == LValue::Kind::INDIRECT)
    {
        emitAccess(ILCommandType::CHECK_LOCATION, target, 0, location);
        return target.m_operand;
    }
    const auto result = newRegister();
    emitAccess(ILCommandType::ADDRESS_OF, target, result, location);
    return result;
}

size_t TinaCompiler::load(LValue target, TinaSourceLocation location)
{
    const auto result = newRegister();
    emitAccess(ILCommandType::LOAD, target, result, location);
    return result;
}

void TinaCompiler::store(LValue target, size_t value, TinaSourceLocation location)
{
    emitAccess(ILCommandType::STORE, target, value, location);
}

void TinaCompiler::emitAccess(ILCommandType command, LValue target, size_t valueRegister, TinaSourceLocation location)
{
    ILCmd instruction{command, location, valueRegister, target.m_operand, target.m_indexRegister};
    instruction.m_targetKind = target.m_kind;
    emit(instruction);
}

size_t TinaCompiler::constant(TinaVal value, TinaSourceLocation location)
{
    const auto result = newRegister();
    emit({ILCommandType::LOAD_CONST, location, result, m_program.m_constVal.size()});
    m_program.m_constVal.push_back(std::move(value));
    return result;
}

size_t TinaCompiler::globalSlot(const std::string& name)
{
    const auto inserted = m_globals.emplace(name, m_program.m_globalNames.size());
    if (inserted.second)
        m_program.m_globalNames.push_back(name);
    return inserted.first->second;
}

size_t TinaCompiler::newRegister()
{
    return m_function->m_registerCount++;
}

void TinaCompiler::emitReturn(size_t value, TinaSourceLocation location)
{
    if (value == INVALID_REGISTER)
        emit({ILCommandType::RET_NIL, location});
    else
        emit({ILCommandType::RET, location, value});
}

size_t TinaCompiler::emit(ILCmd command)
{
    const auto index = m_program.m_cmdList.size();
    m_program.m_cmdList.push_back(command);
    return index;
}
}
