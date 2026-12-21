
#pragma once
#include "TinaTokenizer.h"
#include <cstdint>
#include <map>
#include <memory>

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

// In a REF, the high byte selects a region. The low 56 bits are a data ID or a CODE instruction index.
enum class TinaAddressRegion : uint8_t { GLOBAL = 1, STACK, ARRAY_ELEMENT, CODE };

struct TinaArray;
struct TinaAddressTable;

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
    static TinaVal makeReference(TinaAddressRegion region, uint64_t index);
    TinaAddressRegion addressRegion() const;
    uint64_t addressIndex() const;
    std::string toStr() const;
    bool operator==(const TinaVal& other) const;

	union
	{
        int64_t m_valI;
        double m_valF;
        bool m_valB;
        size_t m_funcIndex;
        uint64_t m_address;
    } m_data = {};
    TinaValType m_type = TinaValType::NIL;
    std::string m_string;
    std::shared_ptr<TinaArray> m_array;
};

// Only address-taken slots need an identity. The values themselves remain contiguous.
class TinaStorage : public std::enable_shared_from_this<TinaStorage>
{
public:
    explicit TinaStorage(TinaAddressRegion region, std::vector<TinaVal> values = {});
    ~TinaStorage();
    TinaStorage(const TinaStorage&) = delete;
    TinaStorage& operator=(const TinaStorage&) = delete;

    size_t size() const { return m_values.size(); }
    size_t maxSize() const { return m_values.max_size(); }
    TinaVal& operator[](size_t index) { return m_values.at(index); }
    const TinaVal& operator[](size_t index) const { return m_values.at(index); }
    void resize(size_t size);

    TinaVal addressOf(size_t index);
    static bool isLive(const TinaVal& reference);

private:
    friend class TinaRunTime;
    struct Location
    {
        std::shared_ptr<TinaStorage> m_storage;
        size_t m_index;
        TinaVal& value() const { return (*m_storage)[m_index]; }
    };

    static Location resolve(const TinaVal& reference, TinaSourceLocation location);
    TinaVal stackPointer();
    size_t stackPosition(const TinaVal& cursor, TinaSourceLocation location) const;
    TinaVal registerAddress(size_t index, bool cursor);
    void discardAddresses(size_t first, bool keepBoundary);

    TinaAddressRegion m_region;
    std::vector<TinaVal> m_values;
    std::map<std::pair<size_t, bool>, uint64_t> m_addresses;
    std::shared_ptr<TinaAddressTable> m_addressTable;
};

struct TinaArray : TinaStorage
{
    explicit TinaArray(std::vector<TinaVal> elements = {})
        : TinaStorage(TinaAddressRegion::ARRAY_ELEMENT, std::move(elements)) {}
};

TinaVal valReadNumber(const std::string& text, TinaSourceLocation location);
TinaVal valNegate(const TinaVal& value, TinaSourceLocation location);
bool valCondition(const TinaVal& value, TinaSourceLocation location);
TinaVal valBinary(TokenType op, const TinaVal& left, const TinaVal& right, TinaSourceLocation location);
}
