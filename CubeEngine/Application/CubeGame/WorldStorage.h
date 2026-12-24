#pragma once

#include "Math/Quaternion.h"
#include "rapidjson/document.h"
#include <array>
#include <filesystem>

namespace tzw
{
class EditorCamera;
class CameraBookmarks
{
  public:
    static constexpr size_t Count = 3;
    bool occupied(size_t i) const { return i < Count && m_slots[i].valid; }
    void record(size_t i, EditorCamera& camera);
    bool recall(size_t i, EditorCamera& camera) const;
    void serialize(rapidjson::Value& out, rapidjson::Document::AllocatorType& allocator) const;
    void unserialize(const rapidjson::Value& data);
    unsigned revision() const { return m_revision; }

  private:
    struct View
    {
        vec3 position;
        Quaternion rotation;
        float distance = 0;
        bool valid = false;
    };
    std::array<View, Count> m_slots;
    unsigned m_revision = 0;
};

// A complete slot has metadata. The other slot may contain an interrupted write.
namespace WorldStorage
{
bool validName(const std::string& name);
bool canCreate(const std::filesystem::path& playerData, const std::string& name);
std::filesystem::path latest(const std::filesystem::path& folder);
std::filesystem::path next(const std::filesystem::path& folder);
}
}
