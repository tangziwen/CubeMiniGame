#include "ScenerySystem.h"
#include "Rail/RailSystem.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace tzw
{
namespace
{
bool readVector(const rapidjson::Value& data, vec3& out)
{
    if (!data.IsArray() || data.Size() != 3)
        return false;
    for (int i = 0; i < 3; ++i)
    {
        if (!data[i].IsNumber() || !std::isfinite(data[i].GetFloat()))
            return false;
        out[i] = data[i].GetFloat();
    }
    return true;
}
bool hasText(const rapidjson::Value& obj, const char* key)
{
    return obj.HasMember(key) && obj[key].IsString() && obj[key].GetStringLength() > 0;
}
bool hasInt(const rapidjson::Value& obj, const char* key)
{
    return obj.HasMember(key) && obj[key].IsInt();
}
bool readPose(const rapidjson::Value& obj, SceneryPose& pose)
{
    if (!obj.HasMember("Position") || !readVector(obj["Position"], pose.position) ||
        !obj.HasMember("Yaw") || !obj["Yaw"].IsNumber())
        return false;
    pose.yaw = obj["Yaw"].GetFloat();
    return std::isfinite(pose.yaw);
}
}

vec3 SceneryPose::transform(vec3 p) const
{
    const float a = yaw * .01745329252f;
    const float c = std::cos(a), s = std::sin(a);
    return position + vec3(c * p.x + s * p.z, p.y, c * p.z - s * p.x);
}

SceneryPose SceneryPose::compose(SceneryPose local) const
{
    return {transform(local.position), yaw + local.yaw};
}

SceneryPose SceneryPose::relativeTo(SceneryPose origin) const
{
    return {SceneryPose{{}, -origin.yaw}.transform(position - origin.position), yaw - origin.yaw};
}

bool ScenerySystem::loadCatalog(const rapidjson::Value& data)
{
    if (!data.IsArray() || data.Empty() || !m_nodes.empty())
        return false;
    std::vector<SceneryDefinition> catalog;
    for (const auto& item : data.GetArray())
    {
        if (!item.IsObject() || !hasText(item, "Id") || !hasText(item, "Name") || !hasInt(item, "Icon") ||
            item.HasMember("Pieces") == item.HasMember("Members"))
            return false;
        SceneryDefinition def;
        def.id = item["Id"].GetString();
        def.name = item["Name"].GetString();
        def.icon = item["Icon"].GetInt();
        if (item.HasMember("GroupStarter") && !item["GroupStarter"].IsBool())
            return false;
        def.groupStarter = item.HasMember("GroupStarter") && item["GroupStarter"].IsTrue();
        def.prop = item.HasMember("Prop") && item["Prop"].IsTrue();
        def.category = def.prop ? SceneryCategory::Decoration : SceneryCategory::Basic;
        if (item.HasMember("Category"))
        {
            if (!hasText(item, "Category"))
                return false;
            const std::string category = item["Category"].GetString();
            if (category == "Station")
                def.category = SceneryCategory::Station;
            else if (category == "Foundation")
                def.category = SceneryCategory::Foundation;
            else if (category == "Structure")
                def.category = SceneryCategory::Structure;
            else if (category == "Basic")
                def.category = SceneryCategory::Basic;
            else if (category == "Decoration")
                def.category = SceneryCategory::Decoration;
            else
                return false;
        }
        if (def.groupStarter && def.category != SceneryCategory::Foundation && def.category != SceneryCategory::Station)
            return false;
        if (def.icon < 0 || def.icon >= 40 || std::any_of(catalog.begin(), catalog.end(),
                [&](const SceneryDefinition& other) { return other.id == def.id; }))
            return false;
        if (item.HasMember("Members"))
        {
            def.category = SceneryCategory::Prefab;
            if (!item["Members"].IsArray() || item["Members"].Empty() || item.HasMember("Sockets"))
                return false;
            for (const auto& child : item["Members"].GetArray())
            {
                SceneryMember member;
                if (!child.IsObject() || !hasText(child, "Definition") || !readPose(child, member.local))
                    return false;
                member.definition = child["Definition"].GetString();
                def.members.push_back(member);
            }
            catalog.push_back(def);
            continue;
        }
        if (!item["Pieces"].IsArray() || item["Pieces"].Empty())
            return false;
        for (const auto& piece : item["Pieces"].GetArray())
        {
            SceneryPiece part;
            if (!piece.IsObject() || !hasText(piece, "Shape") || !piece.HasMember("Size") ||
                !readVector(piece["Size"], part.size) || std::min({part.size.x, part.size.y, part.size.z}) <= 0)
                return false;
            part.shape = piece["Shape"].GetString();
            if (part.shape == "Model" && hasText(piece, "Path"))
                part.model = piece["Path"].GetString();
            else if (part.shape != "Box" && part.shape != "Wedge" && part.shape != "Cylinder")
                return false;
            part.center.y = part.size.y * .5f;
            if ((piece.HasMember("Center") && !readVector(piece["Center"], part.center)) ||
                (piece.HasMember("Color") && !readVector(piece["Color"], part.color)))
                return false;
            def.pieces.push_back(part);
        }
        if (item.HasMember("StationEdges"))
        {
            if (!item["StationEdges"].IsArray() || item["StationEdges"].Empty() ||
                !item.HasMember("HalfLength") || !item["HalfLength"].IsNumber())
                return false;
            def.halfLength = item["HalfLength"].GetFloat();
            if (def.halfLength <= 0)
                return false;
            for (const auto& edge : item["StationEdges"].GetArray())
            {
                if (!edge.IsNumber())
                    return false;
                def.stationEdges.push_back(edge.GetFloat());
            }
            def.trackKit = item.HasMember("TrackKit") && item["TrackKit"].IsTrue();
        }
        if (item.HasMember("Sockets"))
        {
            if (!item["Sockets"].IsArray())
                return false;
            for (const auto& socket : item["Sockets"].GetArray())
            {
                ScenerySocket point;
                if (!socket.IsObject() || !hasText(socket, "Type") || !readPose(socket, point.pose))
                    return false;
                point.type = socket["Type"].GetString();
                if (socket.HasMember("Mate") && !hasText(socket, "Mate"))
                    return false;
                point.mate = socket.HasMember("Mate") ? socket["Mate"].GetString() : point.type;
                def.sockets.push_back(point);
            }
        }
        catalog.push_back(def);
    }
    for (const auto& def : catalog)
        for (const auto& member : def.members)
            if (std::none_of(catalog.begin(), catalog.end(), [&](const SceneryDefinition& other)
                { return other.id == member.definition && !other.isTemplate(); }))
                return false;
    m_catalog.swap(catalog);
    return true;
}

const SceneryDefinition* ScenerySystem::findDefinition(const std::string& id) const
{
    for (const auto& definition : m_catalog)
        if (definition.id == id)
            return &definition;
    return nullptr;
}

const SceneryNode* ScenerySystem::find(int id) const
{
    auto it = m_nodes.find(id);
    return it == m_nodes.end() ? nullptr : &it->second;
}

SceneryPose ScenerySystem::worldPose(int id) const
{
    const SceneryNode* node = find(id);
    if (!node)
        return {};
    return node->parent ? find(node->parent)->local.compose(node->local) : node->local;
}

int ScenerySystem::resolveTarget(int leaf, int context) const
{
    const SceneryNode* node = find(leaf);
    if (!node || node->isGroup())
        return 0;
    if (context)
        return node->parent == context ? leaf : 0;
    return node->parent ? node->parent : leaf;
}

int ScenerySystem::pick(const Ray& ray, float& distance, int ignore, int moving) const
{
    int hitId = 0;
    for (const auto& [id, node] : m_nodes)
    {
        if (node.isGroup() || id == ignore || (ignore && node.parent == ignore) || id == moving)
            continue;
        const SceneryPose pose = node.parent ? find(node.parent)->local.compose(node.local) : node.local;
        const SceneryPose inverse{{}, -pose.yaw};
        const vec3 origin = inverse.transform(ray.origin() - pose.position);
        const vec3 direction = inverse.transform(ray.direction());
        for (const auto& piece : findDefinition(node.definition)->pieces)
        {
            // Clip a ray in the unit primitive. Keep t in world units, even for nonuniform scales.
            vec3 p = (origin - piece.center) / piece.size;
            vec3 d = direction / piece.size;
            float nearT = 0, farT = distance;
            auto clip = [&](float value, float velocity)
            {
                if (std::abs(velocity) < 1.e-8f)
                    return value <= 0;
                const float t = -value / velocity;
                if (velocity < 0)
                    nearT = std::max(nearT, t);
                else
                    farT = std::min(farT, t);
                return nearT <= farT;
            };
            bool inside = true;
            for (int axis = 0; axis < 3 && inside; ++axis)
                inside = clip(p[axis] - .5f, d[axis]) && clip(-p[axis] - .5f, -d[axis]);
            if (!inside || (piece.shape == "Wedge" && !clip(p.y - p.z, d.y - d.z)))
                continue;
            if (piece.shape == "Cylinder")
            {
                const float a = d.x * d.x + d.z * d.z;
                const float b = p.x * d.x + p.z * d.z;
                const float c = p.x * p.x + p.z * p.z - .25f;
                if (a < 1.e-14f)
                {
                    if (c > 0)
                        continue;
                }
                else
                {
                    const float disc = b * b - a * c;
                    if (disc < 0)
                        continue;
                    const float root = std::sqrt(disc);
                    nearT = std::max(nearT, (-b - root) / a);
                    farT = std::min(farT, (-b + root) / a);
                }
            }
            if (nearT <= farT && nearT < distance)
            {
                distance = nearT;
                hitId = id;
            }
        }
    }
    return hitId;
}

bool ScenerySystem::socketOccupied(int owner, const ScenerySocket& target, vec3 position, int moving) const
{
    for (const auto& [id, node] : m_nodes)
    {
        if (id == owner || id == moving || node.isGroup())
            continue;
        const auto& sockets = findDefinition(node.definition)->sockets;
        if (sockets.empty())
            continue;
        const auto pose = worldPose(id);
        for (const auto& point : sockets)
            if (target.matches(point) && pose.transform(point.pose.position).distance(position) < .005f)
                return true;
    }
    return false;
}

int ScenerySystem::childCount(int group) const
{
    int count = 0;
    for (const auto& [id, node] : m_nodes)
        if (node.parent == group)
            ++count;
    return count;
}

int ScenerySystem::insert(SceneryNode node)
{
    node.id = m_nextId++;
    m_nodes.emplace(node.id, node);
    ++m_revision;
    return node.id;
}

int ScenerySystem::place(const std::string& definition, int parent, SceneryPose world, int material, int tint)
{
    const auto* def = findDefinition(definition);
    if (!def || (parent && (!find(parent) || !find(parent)->isGroup())) ||
        material < 0 || material >= MaterialCount || tint < 0 || tint >= TintCount)
        return 0;
    if (def->isTemplate())
    {
        if (parent)
            return 0;
        const int group = insert({0, 0, "", def->name + " " + std::to_string(m_nextId), world});
        for (const auto& member : def->members)
        {
            const auto* child = findDefinition(member.definition);
            insert({0, group, child->id, child->name, member.local, material, tint});
        }
        return group;
    }
    return insert({0, parent, definition, def->name, world.relativeTo(worldPose(parent)), material, tint});
}

int ScenerySystem::createGroup(int member)
{
    const auto* node = find(member);
    if (!node || node->isGroup() || node->parent)
        return 0;
    const int group = insert({0, 0, "", u8"组 " + std::to_string(m_nextId), node->local});
    joinGroup(member, group);
    return group;
}

std::string ScenerySystem::stationName(int id) const
{
    static const char* names[] = {"Pine Creek","Willow Bend","Cedar Hill","Lakewood","Maple Grove","Birch Vale",
        "Stonebridge","North Pier","Rosebank","Fern Hollow","Blue Lake","Elm Park","Redwood","Snow Peak",
        "Millbrook","West Harbor","Oak Ridge","Rivergate","High Meadow","Eastfield"};
    const std::string base = std::string("Station ") + names[id % std::size(names)];
    std::string name = base;
    int index = 2;
    while (std::any_of(m_nodes.begin(),m_nodes.end(),[&](const auto& row)
        { return row.second.isGroup() && row.second.name == name; }))
        name = base + " " + std::to_string(index++);
    return name;
}

bool ScenerySystem::makeStation(int group)
{
    const auto* node = find(group);
    if (!node || !node->isGroup())
        return false;
    if (!node->station)
    {
        if (node->name == u8"组 " + std::to_string(group))
            m_nodes.at(group).name = stationName(group);
        m_nodes.at(group).station = true;
        ++m_revision;
    }
    return true;
}

bool ScenerySystem::snapRailEnd(vec3& hit, const vec3* start) const
{
    constexpr float reach = .48f;
    float best = reach;
    vec3 result = hit;
    for (const auto& [id,node] : m_nodes)
    {
        if (!node.parent || !find(node.parent)->station)
            continue;
        const auto* def = findDefinition(node.definition);
        if (def->stationEdges.empty())
            continue;
        const auto pose = worldPose(id);
        const vec3 p = SceneryPose{hit}.relativeTo(pose).position;
        if (std::abs(p.x) > def->halfLength + .22f || std::abs(p.y) > .23f)
            continue;
        for (float z : def->stationEdges)
        {
            float x = p.x;
            if (std::abs(std::abs(x)-def->halfLength) < .22f)
                x = std::copysign(def->halfLength,x);
            const vec3 target = pose.transform({x,0,z});
            const float d = target.distance(hit);
            if (d >= best)
                continue;
            if (start)
            {
                const vec3 a = SceneryPose{*start}.relativeTo(pose).position;
                const float dx = std::abs(a.x-x);
                if (dx < .2f || std::abs(a.z-z) > .1f || std::abs(a.y) > .12f ||
                    std::abs(a.z-p.z) > dx*.25f || std::abs(a.y) > dx*.035f)
                    continue;
            }
            best = d;
            result = target;
        }
    }
    hit = result;
    return best < reach;
}

namespace
{
// Ties between different buildings are intentionally left unassigned.
struct GroupCandidate
{
    float distance;
    int group = 0;

    void consider(int parent, float gap)
    {
        if (gap < distance - .001f)
        {
            distance = gap;
            group = parent;
        }
        else if (std::abs(gap - distance) <= .001f && group != parent)
            group = 0;
    }
};
}

int ScenerySystem::nearbyStation(SceneryPose pose) const
{
    GroupCandidate best{5.f};
    for (const auto& [id, node] : m_nodes)
    {
        if (!node.parent || !find(node.parent)->station)
            continue;
        const auto* def = findDefinition(node.definition);
        if (def->stationEdges.empty())
            continue;
        const auto local = pose.relativeTo(worldPose(id)).position;
        if (std::abs(local.y) > 1.2f)
            continue;
        best.consider(node.parent, local.distance({std::clamp(local.x, -def->halfLength, def->halfLength), 0, 0}));
    }
    return best.group;
}

int ScenerySystem::adjacentGroup(const SceneryDefinition& def, SceneryPose pose) const
{
    // Use piece extents in the neighbour's axes. A shared corner or a deep overlap is not a seam.
    // A half-metre block and a two-metre base are offset by half a cell on the default grid.
    constexpr float tolerance[] = {.251f, .13f, .251f};
    GroupCandidate best{.26f};
    for (const auto& [id, node] : m_nodes)
    {
        if (!node.parent)
            continue;
        const auto* other = findDefinition(node.definition);
        if (other->prop && other->stationEdges.empty())
            continue;
        const auto local = pose.relativeTo(worldPose(id));
        if (std::abs(std::remainder(local.yaw, 90.f)) > .1f)
            continue;
        const bool swapAxes = std::abs(std::remainder(local.yaw, 180.f)) > 45.f;
        for (const auto& source : def.pieces)
        {
            const auto center = local.transform(source.center);
            auto size = source.size;
            if (swapAxes)
                std::swap(size.x, size.z);
            for (const auto& target : other->pieces)
            {
                const vec3 delta = center - target.center;
                vec3 targetSize = target.size;
                const vec3 extent = (size + targetSize) * .5f;
                const float gap[] = {std::abs(delta.x) - extent.x, std::abs(delta.y) - extent.y,
                                     std::abs(delta.z) - extent.z};
                for (int axis = 0; axis < 3; ++axis)
                {
                    if (std::abs(gap[axis]) <= tolerance[axis] &&
                        gap[axis] > -std::min(size[axis], targetSize[axis]) + .001f &&
                        gap[(axis+1)%3] < -.01f && gap[(axis+2)%3] < -.01f)
                        best.consider(node.parent, std::abs(gap[axis]));
                }
            }
        }
    }
    return best.group;
}

bool ScenerySystem::joinGroup(int member, int group)
{
    const auto* node = find(member);
    if (!node || node->isGroup() || node->parent || !find(group) || !find(group)->isGroup())
        return false;
    auto& part = m_nodes.at(member);
    part.local = part.local.relativeTo(worldPose(group));
    part.parent = group;
    ++m_revision;
    return true;
}

bool ScenerySystem::detach(int member, int group)
{
    if (!group || !find(member) || find(member)->parent != group)
        return false;
    auto& part = m_nodes.at(member);
    part.local = worldPose(member);
    part.parent = 0;
    if (!childCount(group))
        return remove(group);
    ++m_revision;
    return true;
}

bool ScenerySystem::ungroup(int group)
{
    if (!find(group) || !find(group)->isGroup())
        return false;
    for (auto& [id, node] : m_nodes)
    {
        if (node.parent == group)
        {
            node.local = worldPose(id);
            node.parent = 0;
        }
    }
    return remove(group);
}

int ScenerySystem::duplicate(int id, vec3 offset)
{
    if (!find(id))
        return 0;
    if (m_rail && find(id)->station)
        m_rail->syncStations();
    SceneryNode copy = *find(id);
    copy.local.position += offset;
    if (copy.station)
        copy.name = stationName(m_nextId);
    else if (copy.isGroup())
        copy.name += u8" 副本";
    const int result = insert(copy);
    if (copy.isGroup())
    {
        for (const auto& [key, node] : m_nodes)
        {
            if (node.parent != id)
                continue;
            SceneryNode child = node;
            child.parent = result;
            insert(child);
        }
    }
    if (copy.station && m_rail && !m_rail->copyStationTracks(id,result,offset))
    {
        remove(result);
        return 0;
    }
    return result;
}

bool ScenerySystem::remove(int id)
{
    const auto* node = find(id);
    if (!node)
        return false;
    if (node->parent && childCount(node->parent) == 1)
        return remove(node->parent);
    const bool station = node->station || (node->parent && find(node->parent)->station);
    if (node->isGroup())
    {
        for (auto it = m_nodes.begin(); it != m_nodes.end();)
            if (it->second.parent == id)
                it = m_nodes.erase(it);
            else
                ++it;
    }
    m_nodes.erase(id);
    ++m_revision;
    if (station && m_rail)
        m_rail->syncStations();
    return true;
}

bool ScenerySystem::canMove(int id) const
{
    const auto* node = find(id);
    return node && (!node->station || !m_rail || m_rail->isolatedStation(id));
}

bool ScenerySystem::setPose(int id, SceneryPose local)
{
    if (!find(id))
        return false;
    if (find(id)->station && m_rail && !m_rail->moveStationTracks(id,worldPose(id),local))
        return false;
    m_nodes.at(id).local = local;
    ++m_revision;
    return true;
}

bool ScenerySystem::setPivot(int group, vec3 world)
{
    if (!find(group) || !find(group)->isGroup())
        return false;
    SceneryPose next = worldPose(group);
    next.position = world;
    for (auto& [id, node] : m_nodes)
        if (node.parent == group)
            node.local = worldPose(id).relativeTo(next);
    m_nodes.at(group).local = next;
    ++m_revision;
    return true;
}

bool ScenerySystem::rename(int id, const std::string& name)
{
    if (!find(id) || name.empty())
        return false;
    m_nodes.at(id).name = name;
    ++m_revision;
    return true;
}

void ScenerySystem::serialize(rapidjson::Value& out, rapidjson::Document::AllocatorType& allocator) const
{
    out.SetArray();
    // Empty groups exist only while editing the last member.
    std::unordered_set<int> populated;
    for (const auto& [id, node] : m_nodes)
        if (node.parent)
            populated.insert(node.parent);
    for (const auto& [id, node] : m_nodes)
    {
        if (node.isGroup() && !populated.count(id))
            continue;
        rapidjson::Value item(rapidjson::kObjectType), pos(rapidjson::kArrayType);
        const vec3 p = node.local.position;
        pos.PushBack(p.x, allocator).PushBack(p.y, allocator).PushBack(p.z, allocator);
        item.AddMember("Id", id, allocator);
        item.AddMember("Parent", node.parent, allocator);
        item.AddMember("Definition", node.definition, allocator);
        item.AddMember("Name", node.name, allocator);
        item.AddMember("Position", pos, allocator);
        item.AddMember("Yaw", node.local.yaw, allocator);
        item.AddMember("Material", node.material, allocator);
        item.AddMember("Tint", node.tint, allocator);
        if (node.station)
            item.AddMember("Station", true, allocator);
        out.PushBack(item, allocator);
    }
}

bool ScenerySystem::unserialize(const rapidjson::Value& data)
{
    if (!data.IsArray())
        return false;
    std::map<int, SceneryNode> nodes;
    for (const auto& item : data.GetArray())
    {
        SceneryNode node;
        if (!item.IsObject() || !hasInt(item, "Id") || !hasInt(item, "Parent") ||
            !item.HasMember("Definition") || !item["Definition"].IsString() || !hasText(item, "Name") ||
            !hasInt(item, "Material") || !hasInt(item, "Tint") || !readPose(item, node.local))
            return false;
        node.id = item["Id"].GetInt();
        node.parent = item["Parent"].GetInt();
        node.definition = item["Definition"].GetString();
        node.name = item["Name"].GetString();
        node.material = item["Material"].GetInt();
        node.tint = item["Tint"].GetInt();
        node.station = node.isGroup() && item.HasMember("Station") && item["Station"].IsTrue();
        const auto* def = findDefinition(node.definition);
        if (node.id <= 0 || node.id >= std::numeric_limits<int>::max() / 2 ||
            node.material < 0 || node.material >= MaterialCount || node.tint < 0 || node.tint >= TintCount ||
            (node.isGroup() ? node.parent != 0 : !def || def->isTemplate()) || !nodes.emplace(node.id, node).second)
            return false;
    }
    for (const auto& [id, node] : nodes)
        if (node.parent && (!nodes.count(node.parent) || !nodes.at(node.parent).isGroup()))
            return false;
    m_nodes.swap(nodes);
    m_nextId = m_nodes.empty() ? 1 : m_nodes.rbegin()->first + 1;
    ++m_revision;
    return true;
}
}
