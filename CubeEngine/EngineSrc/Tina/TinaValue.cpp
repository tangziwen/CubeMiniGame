
#include "TinaValue.h"

#include <charconv>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace tzw
{
TinaVal::TinaVal(int value) : TinaVal(static_cast<int64_t>(value))
{
}

TinaVal::TinaVal(int64_t value) : m_type(TinaValType::INT)
{
    m_data.m_valI = value;
}

TinaVal::TinaVal(double value) : m_type(TinaValType::FLOAT)
{
    m_data.m_valF = value;
}

TinaVal::TinaVal(bool value) : m_type(TinaValType::BOOL)
{
    m_data.m_valB = value;
}

TinaVal::TinaVal(const char* value) : TinaVal(std::string(value))
{
}

TinaVal::TinaVal(const std::string& value) : m_type(TinaValType::STRING), m_string(value)
{
}

TinaVal::TinaVal(const std::shared_ptr<TinaArray>& array) : m_type(TinaValType::ARRAY), m_array(array)
{
}

TinaVal TinaVal::makeFunction(size_t index)
{
    TinaVal value;
    value.m_type = TinaValType::FUNC_PTR;
    value.m_data.m_funcIndex = index;
    return value;
}

TinaVal TinaVal::makeReference(TinaAddressRegion region, uint64_t index)
{
    if (index >= (uint64_t{1} << 56))
        throw TinaError({}, "Tina address space is exhausted");
    TinaVal value;
    value.m_type = TinaValType::REF;
    value.m_data.m_address = (static_cast<uint64_t>(region) << 56) | index;
    return value;
}

TinaAddressRegion TinaVal::addressRegion() const
{
    return static_cast<TinaAddressRegion>(m_data.m_address >> 56);
}

uint64_t TinaVal::addressIndex() const
{
    return m_data.m_address & ((uint64_t{1} << 56) - 1);
}

bool TinaVal::operator==(const TinaVal& other) const
{
    if (m_type != other.m_type)
        return false;

    switch (m_type)
    {
    case TinaValType::INT: return m_data.m_valI == other.m_data.m_valI;
    case TinaValType::FLOAT: return m_data.m_valF == other.m_data.m_valF;
    case TinaValType::BOOL: return m_data.m_valB == other.m_data.m_valB;
    case TinaValType::STRING: return m_string == other.m_string;
    case TinaValType::ARRAY: return m_array == other.m_array;
    case TinaValType::FUNC_PTR: return m_data.m_funcIndex == other.m_data.m_funcIndex;
    case TinaValType::REF:
        return m_data.m_address == other.m_data.m_address;
    case TinaValType::NIL: return true;
    }
    return false;
}

namespace
{
constexpr int64_t MAX_INT = std::numeric_limits<int64_t>::max();
constexpr int64_t MIN_INT = std::numeric_limits<int64_t>::min();

bool isNumber(const TinaVal& value)
{
    return value.m_type == TinaValType::INT || value.m_type == TinaValType::FLOAT;
}

double asDouble(const TinaVal& value)
{
    if (value.m_type == TinaValType::INT)
        return static_cast<double>(value.m_data.m_valI);
    return value.m_data.m_valF;
}

std::string formatValue(const TinaVal& value, std::unordered_set<const TinaArray*>& ancestors)
{
    switch (value.m_type)
    {
    case TinaValType::INT:
        return std::to_string(value.m_data.m_valI);
    case TinaValType::FLOAT:
    {
        char buffer[64];
        const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), value.m_data.m_valF);
        std::string text(buffer, result.ptr);
        if (text.find_first_of(".eE") == std::string::npos)
            text += ".0";
        return text;
    }
    case TinaValType::BOOL:
        return value.m_data.m_valB ? "true" : "false";
    case TinaValType::STRING:
        return value.m_string;
    case TinaValType::ARRAY:
    {
        const TinaArray* array = value.m_array.get();
        if (!array)
            return "nil";
        if (!ancestors.insert(array).second)
            return "[...]";

        std::string text = "[";
        for (size_t index = 0; index < array->size(); ++index)
		{
            if (index != 0)
                text += ", ";
            text += formatValue((*array)[index], ancestors);
		}
        ancestors.erase(array);
        return text + ']';
    }
    case TinaValType::FUNC_PTR:
        return "<function>";
    case TinaValType::REF:
        return TinaStorage::isLive(value) ? "<reference>" : "<expired reference>";
    case TinaValType::NIL:
        return "nil";
	}
    return "nil";
}

bool compare(TokenType op, int64_t left, int64_t right)
{
    switch (op)
	{
    case TokenType::TOKEN_TYPE_OP_EQUAL: return left == right;
    case TokenType::TOKEN_TYPE_OP_NOT_EQUAL: return left != right;
    case TokenType::TOKEN_TYPE_OP_LESS: return left < right;
    case TokenType::TOKEN_TYPE_OP_LESS_OR_EQUAL: return left <= right;
    case TokenType::TOKEN_TYPE_OP_GREATER: return left > right;
    default: return left >= right;
    }
}

bool compare(TokenType op, double left, double right)
{
    switch (op)
	{
    case TokenType::TOKEN_TYPE_OP_EQUAL: return left == right;
    case TokenType::TOKEN_TYPE_OP_NOT_EQUAL: return left != right;
    case TokenType::TOKEN_TYPE_OP_LESS: return left < right;
    case TokenType::TOKEN_TYPE_OP_LESS_OR_EQUAL: return left <= right;
    case TokenType::TOKEN_TYPE_OP_GREATER: return left > right;
    default: return left >= right;
    }
}

int64_t integerArithmetic(TokenType op, int64_t left, int64_t right, TinaSourceLocation location)
{
    switch (op)
    {
    case TokenType::TOKEN_TYPE_OP_PLUS:
        if ((right > 0 && left > MAX_INT - right) || (right < 0 && left < MIN_INT - right))
            break;
        return left + right;
    case TokenType::TOKEN_TYPE_OP_MINUS:
        if ((right > 0 && left < MIN_INT + right) || (right < 0 && left > MAX_INT + right))
            break;
        return left - right;
    case TokenType::TOKEN_TYPE_OP_MULTIPLY:
        if ((left > 0 && (right > MAX_INT / left || right < MIN_INT / left)) ||
            (left < 0 && ((right > 0 && left < MIN_INT / right) || (right < 0 && left < MAX_INT / right))))
            break;
        return left * right;
    case TokenType::TOKEN_TYPE_OP_DIVIDE:
        if (right == 0)
            throw TinaError(location, "division by zero");
        if (left == MIN_INT && right == -1)
            break;
        return left / right;
    default:
        throw TinaError(location, "unsupported arithmetic operator");
	}
    throw TinaError(location, "integer overflow");
}

double realArithmetic(TokenType op, double left, double right, TinaSourceLocation location)
{
    double result;
    switch (op)
	{
    case TokenType::TOKEN_TYPE_OP_PLUS: result = left + right; break;
    case TokenType::TOKEN_TYPE_OP_MINUS: result = left - right; break;
    case TokenType::TOKEN_TYPE_OP_MULTIPLY: result = left * right; break;
    case TokenType::TOKEN_TYPE_OP_DIVIDE:
        if (right == 0.0)
            throw TinaError(location, "division by zero");
        result = left / right;
        break;
    default:
        throw TinaError(location, "unsupported arithmetic operator");
	}
    if (!std::isfinite(result))
        throw TinaError(location, "floating-point result is out of range");
    return result;
}
}

std::string TinaVal::toStr() const
{
    std::unordered_set<const TinaArray*> ancestors;
    return formatValue(*this, ancestors);
}

TinaVal valReadNumber(const std::string& text, TinaSourceLocation location)
{
    const char* end = text.data() + text.size();
    if (text.find_first_of(".eE") == std::string::npos)
	{
        int64_t value;
        const std::from_chars_result result = std::from_chars(text.data(), end, value);
        if (result.ec == std::errc() && result.ptr == end)
            return value;
        throw TinaError(location, "invalid or out-of-range integer literal");
    }

    double value;
    const std::from_chars_result result = std::from_chars(text.data(), end, value);
    if (result.ec == std::errc() && result.ptr == end)
        return value;
    throw TinaError(location, "invalid or out-of-range floating-point literal");
}

TinaVal valNegate(const TinaVal& value, TinaSourceLocation location)
{
    if (value.m_type == TinaValType::INT)
	{
        if (value.m_data.m_valI == MIN_INT)
            throw TinaError(location, "integer overflow");
        return -value.m_data.m_valI;
    }
    if (value.m_type == TinaValType::FLOAT)
        return -value.m_data.m_valF;
    throw TinaError(location, "unary '-' requires a number");
}

bool valCondition(const TinaVal& value, TinaSourceLocation location)
{
    if (value.m_type == TinaValType::BOOL)
        return value.m_data.m_valB;
    throw TinaError(location, "expected a boolean");
}

TinaVal valBinary(TokenType op, const TinaVal& left, const TinaVal& right, TinaSourceLocation location)
{
    const bool bothIntegers = left.m_type == TinaValType::INT && right.m_type == TinaValType::INT;
    const bool bothNumbers = isNumber(left) && isNumber(right);
    switch (op)
    {
    case TokenType::TOKEN_TYPE_OP_EQUAL:
    case TokenType::TOKEN_TYPE_OP_NOT_EQUAL:
        if (!bothNumbers)
            return op == TokenType::TOKEN_TYPE_OP_EQUAL ? left == right : !(left == right);
        [[fallthrough]];
    case TokenType::TOKEN_TYPE_OP_LESS:
    case TokenType::TOKEN_TYPE_OP_LESS_OR_EQUAL:
    case TokenType::TOKEN_TYPE_OP_GREATER:
    case TokenType::TOKEN_TYPE_OP_GREATER_OR_EQUAL:
        if (!bothNumbers)
            throw TinaError(location, "comparison requires two numbers");
        if (bothIntegers)
            return compare(op, left.m_data.m_valI, right.m_data.m_valI);
        return compare(op, asDouble(left), asDouble(right));
    case TokenType::TOKEN_TYPE_OP_PLUS:
        if (left.m_type == TinaValType::STRING && right.m_type == TinaValType::STRING)
            return left.m_string + right.m_string;
        [[fallthrough]];
    default:
        if (!bothNumbers)
            throw TinaError(location, "arithmetic requires two numbers");
        if (bothIntegers)
            return integerArithmetic(op, left.m_data.m_valI, right.m_data.m_valI, location);
        return realArithmetic(op, asDouble(left), asDouble(right), location);
	}
}
}
