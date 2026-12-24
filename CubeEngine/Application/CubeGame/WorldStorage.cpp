#include "WorldStorage.h"
#include "Game/EditorCamera.h"
#include <cmath>

namespace tzw
{
void CameraBookmarks::record(size_t i, EditorCamera& camera)
{
    if (i >= Count)
        return;
    const bool city = camera.mode() == EditorCamera::Mode::CityBuilder;
    m_slots[i] = {city ? camera.focusPosition() : camera.getPos(), camera.getRotateQ(),
                  city ? camera.focusDistance() : 0.f, true};
    ++m_revision;
}

bool CameraBookmarks::recall(size_t i, EditorCamera& camera) const
{
    if (!occupied(i))
        return false;
    const View& v = m_slots[i];
    camera.setMode(v.distance > 0 ? EditorCamera::Mode::CityBuilder : EditorCamera::Mode::Free);
    camera.setRotateQ(v.rotation);
    if (v.distance > 0)
        camera.setCityBuilderView(v.position, v.distance);
    else
        camera.setPos(v.position);
    return true;
}

void CameraBookmarks::serialize(rapidjson::Value& out, rapidjson::Document::AllocatorType& allocator) const
{
    out.SetArray();
    for (const View& v : m_slots)
    {
        rapidjson::Value item;
        if (v.valid)
        {
            item.SetArray();
            item.PushBack(v.position.x, allocator).PushBack(v.position.y, allocator).PushBack(v.position.z, allocator);
            item.PushBack(v.rotation.x, allocator).PushBack(v.rotation.y, allocator)
                .PushBack(v.rotation.z, allocator).PushBack(v.rotation.w, allocator).PushBack(v.distance, allocator);
        }
        out.PushBack(item, allocator);
    }
}

void CameraBookmarks::unserialize(const rapidjson::Value& data)
{
    m_slots = {};
    if (!data.IsArray())
        return;
    for (unsigned i = 0; i < Count && i < data.Size(); ++i)
    {
        const auto& item = data[i];
        if (!item.IsArray() || item.Size() != 8)
            continue;
        bool valid = true;
        for (const auto& n : item.GetArray())
            valid = valid && n.IsNumber() && std::isfinite(n.GetFloat());
        if (!valid || item[7].GetFloat() < 0)
            continue;
        Quaternion q(item[3].GetFloat(), item[4].GetFloat(), item[5].GetFloat(), item[6].GetFloat());
        if (std::abs(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w - 1.f) > .01f)
            continue;
        m_slots[i] = {{item[0].GetFloat(), item[1].GetFloat(), item[2].GetFloat()}, q, item[7].GetFloat(), true};
    }
}

namespace WorldStorage
{
namespace fs = std::filesystem;
bool validName(const std::string& name)
{
    return !name.empty() && name.size() < 64 && name.find_first_of("\\/:*?\"<>|") == std::string::npos &&
           name.back() != '.' && name.back() != ' ';
}

bool canCreate(const fs::path& playerData, const std::string& name)
{
    if (!validName(name))
        return false;
    for (const char* folder : {"Save", "AutoSave"})
    {
        std::error_code error;
        if (fs::exists(playerData / folder / fs::u8path(name), error) || error)
            return false;
    }
    return true;
}

fs::path latest(const fs::path& folder)
{
    fs::path result;
    auto newest = fs::file_time_type::min();
    for (const char* slot : {"A", "B"})
    {
        std::error_code error;
        auto path = folder / slot;
        auto time = fs::last_write_time(path / "meta.json", error);
        if (!error && time > newest)
        {
            result = path;
            newest = time;
        }
    }
    return result;
}

fs::path next(const fs::path& folder)
{
    return folder / (latest(folder).filename() == "A" ? "B" : "A");
}
}
}
