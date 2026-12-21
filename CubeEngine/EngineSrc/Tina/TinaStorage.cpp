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
        std::weak_ptr<TinaStorage> owner;
        size_t index = 0;
        bool cursor = false;
    };

    struct Region
    {
        uint64_t nextId = 1;
        std::unordered_map<uint64_t, Target> targets;
    };

    std::mutex mutex;
    std::array<Region, 3> regions;

    Region& dataRegion(TinaAddressRegion region)
    {
        return regions.at(static_cast<size_t>(region) - 1);
    }

    static const std::shared_ptr<TinaAddressTable>& get()
    {
        static const auto table = std::make_shared<TinaAddressTable>();
        return table;
    }

    Target find(const TinaVal& reference)
    {
        std::lock_guard<std::mutex> lock(mutex);
        const auto region = reference.addressRegion();
        if (region < TinaAddressRegion::GLOBAL || region > TinaAddressRegion::ARRAY_ELEMENT)
            return {};
        const auto& targets = dataRegion(region).targets;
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
    std::lock_guard<std::mutex> lock(m_addressTable->mutex);
    while (it != m_addresses.end())
    {
        // A saved SP still denotes this boundary after popping the slot at that index.
        if (keepBoundary && it->first.first == first && it->first.second)
        {
            ++it;
            continue;
        }
        m_addressTable->dataRegion(m_region).targets.erase(it->second);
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
    const auto key = std::make_pair(index, cursor);
    std::lock_guard<std::mutex> lock(m_addressTable->mutex);
    const auto existing = m_addresses.find(key);
    if (existing != m_addresses.end())
        return TinaVal::makeReference(m_region, existing->second);
    auto& region = m_addressTable->dataRegion(m_region);
    const auto address = TinaVal::makeReference(m_region, region.nextId);
    const auto id = region.nextId++;
    const auto entry = m_addresses.emplace(key, id);
    try
    {
        region.targets.emplace(id, TinaAddressTable::Target{shared_from_this(), index, cursor});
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
        const auto target = TinaAddressTable::get()->find(cursor);
        if (target.cursor && target.owner.lock().get() == this && target.index <= size())
            return target.index;
    }
    throw TinaError(location, "Tina SP requires a live cursor into the current stack");
}

TinaStorage::Location TinaStorage::resolve(const TinaVal& reference, TinaSourceLocation location)
{
    if (reference.m_type != TinaValType::REF)
        throw TinaError(location, "dereference requires a reference");
    if (reference.addressRegion() == TinaAddressRegion::CODE)
        throw TinaError(location, "code address is not a data location");
    const auto target = TinaAddressTable::get()->find(reference);
    auto owner = target.owner.lock();
    if (!owner)
        throw TinaError(location, "cannot dereference an expired reference");
    if (target.cursor)
        throw TinaError(location, "stack cursor is not a data location");
    return {std::move(owner), target.index};
}

bool TinaStorage::isLive(const TinaVal& reference)
{
    return reference.m_type == TinaValType::REF &&
           (reference.addressRegion() == TinaAddressRegion::CODE || !TinaAddressTable::get()->find(reference).owner.expired());
}
}
