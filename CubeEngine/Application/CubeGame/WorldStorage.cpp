#include "WorldStorage.h"
#include "Game/EditorCamera.h"
#include "Utility/log/Log.h"
#include "rapidjson/filereadstream.h"
#include <cmath>
#include <cstdio>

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
    return !name.empty() && name.size() < 64 && name.find('\0') == std::string::npos &&
           name.find_first_of("\\/:*?\"<>|") == std::string::npos &&
           name.back() != '.' && name.back() != ' ';
}

bool canCreate(const fs::path& playerData, const std::string& name)
{
    if (!validName(name))
        return false;
    for (const char* folder : {"Save", "AutoSave", "Backup"})
    {
        std::error_code error;
        if (fs::exists(playerData / folder / fs::u8path(name), error) || error)
            return false;
    }
    return true;
}

bool unserializeObject(const fs::path& path, rapidjson::Document& doc)
{
    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"rb") != 0)
    {
        tlogError("Cannot open save file %s", path.u8string().c_str());
        return false;
    }
    char buffer[16384];
    rapidjson::FileReadStream stream(file, buffer, sizeof(buffer));
    doc.ParseStream<rapidjson::kParseValidateEncodingFlag>(stream);
    const bool ok = !ferror(file) && !doc.HasParseError() && doc.IsObject();
    fclose(file);
    if (!ok)
        tlogError("Invalid save file %s at offset %zu", path.u8string().c_str(), doc.GetErrorOffset());
    return ok;
}

namespace
{
bool hasSnapshotFiles(const fs::path& folder)
{
    for (const char* file : {"meta.json", "StaticObj.json", "player.json", "Rail.json", "Terrain.json", "TerrainPages.bin"})
    {
        std::error_code error;
        if (!fs::is_regular_file(folder / file, error))
            return false;
    }
    return true;
}

bool hasVector(const rapidjson::Value& object, const char* key, unsigned size)
{
    if (!object.HasMember(key) || !object[key].IsArray() || object[key].Size() != size)
        return false;
    for (const auto& value : object[key].GetArray())
        if (!value.IsNumber() || !std::isfinite(value.GetFloat()))
            return false;
    return true;
}

bool hasText(const rapidjson::Value& object, const char* key)
{
    return object.HasMember(key) && object[key].IsString();
}
}

bool validIslands(const rapidjson::Value& islands)
{
    if (!islands.IsArray())
        return false;
    for (const auto& island : islands.GetArray())
    {
        if (!island.IsObject() || !hasText(island, "UID") || !hasVector(island, "pos", 3) ||
            !hasVector(island, "rotate", 4) || !island.HasMember("partList") || !island["partList"].IsArray())
            return false;
        for (const auto& part : island["partList"].GetArray())
        {
            if (!part.IsObject() || !part.HasMember("type") || !part["type"].IsInt() ||
                !hasText(part, "UID") || !hasText(part, "ItemName") || !hasText(part, "PartSurface") ||
                !hasVector(part, "pos", 3) || !hasVector(part, "rotate", 4) || !hasVector(part, "Color", 3))
                return false;
        }
    }
    return true;
}

bool Snapshot::unserialize(const fs::path& folder, const std::string& name)
{
    if (folder.empty() || !validName(name) || !hasSnapshotFiles(folder) ||
        !unserializeObject(folder / "meta.json", meta) ||
        !hasText(meta, "WorldName") || meta["WorldName"] != name.c_str() ||
        !meta.HasMember("GameMode") || !meta["GameMode"].IsInt() ||
        !meta.HasMember("TerrainProceduralType") || !meta["TerrainProceduralType"].IsInt() ||
        !meta.HasMember("ProceduralSeed") || !meta["ProceduralSeed"].IsInt())
        return false;

    if (!unserializeObject(folder / "player.json", player) || !hasVector(player, "PlayerPos", 3) ||
        !hasVector(player, "PlayerRot", 4) || !unserializeObject(folder / "StaticObj.json", objects) ||
        !objects.HasMember("Scenery") || !objects.HasMember("Water") || !objects.HasMember("Vegetation") ||
        (objects.HasMember("StaticIslandList") && !validIslands(objects["StaticIslandList"])) ||
        !unserializeObject(folder / "Rail.json", rail))
        return false;
    return true;
}

bool serializeManual(const fs::path& playerData, const std::string& name,
                     const std::function<bool(const fs::path&)>& write)
{
    if (!validName(name))
        return false;
    const fs::path world = fs::u8path(name);
    const fs::path target = playerData / "Save" / world;
    const fs::path pending = playerData / "Pending" / world;
    const fs::path backup = playerData / "Backup" / world;
    try
    {
        fs::create_directories(target.parent_path());
        fs::create_directories(backup.parent_path());
        for (const fs::path& path : {target, pending, backup})
        {
            if (fs::is_symlink(path) || (fs::exists(path) && !fs::is_directory(path)))
            {
                tlogError("Invalid save directory %s", path.u8string().c_str());
                return false;
            }
        }
        fs::remove_all(pending);
        fs::create_directories(pending);
        if (!write(pending) || !hasSnapshotFiles(pending))
        {
            fs::remove_all(pending);
            return false;
        }

        // Until publication succeeds the previous world is reachable in Save or Backup.
        const bool replacing = fs::exists(target);
        if (replacing)
        {
            fs::remove_all(backup);
            fs::rename(target, backup);
        }
        std::error_code error;
        fs::rename(pending, target, error);
        if (!error)
            return true;
        tlogError("Cannot publish %s: %s", target.u8string().c_str(), error.message().c_str());
        if (replacing)
            fs::rename(backup, target);
    }
    catch (const fs::filesystem_error& error)
    {
        tlogError("Cannot save %s: %s", target.u8string().c_str(), error.what());
    }
    return false;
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
