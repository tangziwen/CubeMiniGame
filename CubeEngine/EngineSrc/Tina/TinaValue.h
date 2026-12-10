
#pragma once
#include "TinaTokenizer.h"
#include <cstdint>
#include <memory>
#include <variant>

namespace tzw
{
enum class TinaValType
{
    NIL,
    INT,
    FLOAT,
    STRING,
    BOOL,
    ARRAY,
    FUNC_PTR,
    REF
};

struct TinaArray;

struct TinaVal
{
    TinaVal() = default;
    TinaVal(int value);
    TinaVal(int64_t value);
    TinaVal(double value);
    TinaVal(bool value);
    TinaVal(const char* value);
    TinaVal(const std::string& value);
    explicit TinaVal(const std::shared_ptr<TinaArray>& array);

    static TinaVal makeFunction(size_t index);
    static TinaVal makeReference(const std::weak_ptr<TinaVal>& target);
    std::string toStr() const;
    bool operator==(const TinaVal& other) const;

	union
	{
        int64_t m_valI;
        double m_valF;
        bool m_valB;
        size_t m_funcIndex;
    } m_data = {};
    TinaValType m_type = TinaValType::NIL;
    std::string m_string;
    std::shared_ptr<TinaArray> m_array;
    std::weak_ptr<TinaVal> m_reference;
};

class TinaSlot
{
public:
    TinaSlot() = default;
    explicit TinaSlot(const TinaVal& value) : m_storage(value) {}
    TinaSlot(TinaSlot&&) noexcept = default;
    TinaSlot& operator=(TinaSlot&&) noexcept = default;

    TinaVal& value();
    const TinaVal& value() const;
    TinaVal takeAddress();

private:
    std::variant<TinaVal, std::shared_ptr<TinaVal>> m_storage;
};

struct TinaArray
{
    std::vector<TinaSlot> m_elements;
};

TinaVal valReadNumber(const std::string& text, TinaSourceLocation location);
TinaVal valNegate(const TinaVal& value, TinaSourceLocation location);
bool valCondition(const TinaVal& value, TinaSourceLocation location);
TinaVal valBinary(TokenType op, const TinaVal& left, const TinaVal& right, TinaSourceLocation location);
}
