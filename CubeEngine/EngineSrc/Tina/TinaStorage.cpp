#include "TinaValue.h"

#include <array>
#include <mutex>
#include <unordered_map>

namespace tzw
{
struct TinaAddressTable
{
    struct Target
    {
        std::weak_ptr<TinaStorage> m_owner;
        size_t m_index = 0;
        bool m_cursor = false;
    };

    struct Region
    {
        uint64_t m_nextId = 1;
        std::unordered_map<uint64_t, Target> m_targets;
    };

    std::mutex m_mutex;
    std::array<Region, 3> m_regions;

    Region& dataRegion(TinaAddressRegion region)
    {
        return m_regions.at(static_cast<size_t>(region) - 1);
    }

    static const std::shared_ptr<TinaAddressTable>& get()
    {
        static const std::shared_ptr<TinaAddressTable> table = std::make_shared<TinaAddressTable>();
        return table;
    }

    Target find(const TinaVal& reference)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const TinaAddressRegion region = reference.addressRegion();
        if (region < TinaAddressRegion::GLOBAL || region > TinaAddressRegion::ARRAY_ELEMENT)
            return {};
        const auto& targets = dataRegion(region).m_targets;
        const auto it = targets.find(reference.addressIndex());
        return it == targets.end() ? Target{} : it->second;
    }
};

TinaStorage::TinaStorage(TinaAddressRegion region, std::vector<TinaVal> values)
    : m_region(region), m_values(std::move(values)), m_addressTable(TinaAddressTable::get())
{
}

TinaStorage::~TinaStorage()
{
    discardAddresses(0, false);
}

void TinaStorage::discardAddresses(size_t first, bool keepBoundary)
{
    auto it = m_addresses.lower_bound({first, false});
    if (it == m_addresses.end())
        return;
    std::lock_guard<std::mutex> lock(m_addressTable->m_mutex);
    while (it != m_addresses.end())
    {
        // A saved SP still denotes this boundary after popping the slot at that index.
        if (keepBoundary && it->first.first == first && it->first.second)
        {
            ++it;
            continue;
        }
        m_addressTable->dataRegion(m_region).m_targets.erase(it->second);
        it = m_addresses.erase(it);
    }
}

void TinaStorage::resize(size_t size)
{
    if (size < m_values.size())
        discardAddresses(size, true);
    m_values.resize(size);
}

TinaVal TinaStorage::registerAddress(size_t index, bool cursor)
{
    const std::pair<size_t, bool> key = std::make_pair(index, cursor);
    std::lock_guard<std::mutex> lock(m_addressTable->m_mutex);
    const auto existing = m_addresses.find(key);
    if (existing != m_addresses.end())
        return TinaVal::makeReference(m_region, existing->second);
    TinaAddressTable::Region& region = m_addressTable->dataRegion(m_region);
    const TinaVal address = TinaVal::makeReference(m_region, region.m_nextId);
    const uint64_t id = region.m_nextId++;
    const auto entry = m_addresses.emplace(key, id);
    try
    {
        region.m_targets.emplace(id, TinaAddressTable::Target{shared_from_this(), index, cursor});
    }
    catch (...)
    {
        m_addresses.erase(entry.first);
        throw;
    }
    return address;
}

TinaVal TinaStorage::addressOf(size_t index)
{
    if (index >= size())
        throw TinaError({}, "address index is out of bounds");
    return registerAddress(index, false);
}

TinaVal TinaStorage::stackPointer()
{
    return registerAddress(size(), true);
}

size_t TinaStorage::stackPosition(const TinaVal& cursor, TinaSourceLocation location) const
{
    if (cursor.m_type == TinaValType::REF && cursor.addressRegion() == TinaAddressRegion::STACK)
    {
        const TinaAddressTable::Target target = TinaAddressTable::get()->find(cursor);
        if (target.m_cursor && target.m_owner.lock().get() == this && target.m_index <= size())
            return target.m_index;
    }
    throw TinaError(location, "Tina SP requires a live cursor into the current stack");
}

TinaStorage::Location TinaStorage::resolve(const TinaVal& reference, TinaSourceLocation location)
{
    if (reference.m_type != TinaValType::REF)
        throw TinaError(location, "dereference requires a reference");
    if (reference.addressRegion() == TinaAddressRegion::CODE)
        throw TinaError(location, "code address is not a data location");
    const TinaAddressTable::Target target = TinaAddressTable::get()->find(reference);
    std::shared_ptr<TinaStorage> owner = target.m_owner.lock();
    if (!owner)
        throw TinaError(location, "cannot dereference an expired reference");
    if (target.m_cursor)
        throw TinaError(location, "stack cursor is not a data location");
    return {std::move(owner), target.m_index};
}

bool TinaStorage::isLive(const TinaVal& reference)
{
    return reference.m_type == TinaValType::REF &&
           (reference.addressRegion() == TinaAddressRegion::CODE || !TinaAddressTable::get()->find(reference).m_owner.expired());
}
}
