#include "LayoutVegetation.h"

#include "3D/Model/Model.h"
#include "3D/Vegetation/FoliageSystem.h"
#include "Scene/ScenePickingSystem.h"
#include "Utility/log/Log.h"

#include "3D/Terrain/TerrainEditSystem.h"
#include <cmath>
#include <algorithm>

namespace tzw {
namespace
{
constexpr std::array<const char*, 2> PlantNames = {"SimpleTree", "SimpleGrass"};

InstanceData plantInstance(const vec3& ground, const AABB& bounds)
{
    InstanceData instance{};
    instance.transform.setTranslate(ground - vec3(0, bounds.min().y, 0));
    instance.extraInfo = vec4(1, 1, 1, 1);
    return instance;
}
}

LayoutVegetation::~LayoutVegetation()
{
    for (auto& group : m_groups)
    {
        if (group.planted)
            FoliageSystem::shared()->removeFoliage(group.planted);
        if (group.preview)
            FoliageSystem::shared()->removeFoliage(group.preview);
    }
}

void LayoutVegetation::initVisuals()
{
    auto* foliage = FoliageSystem::shared();
    for (size_t i = 0; i < m_groups.size(); ++i)
    {
        auto& group = m_groups[i];
        if (group.planted)
            continue;
        auto* info = foliage->getVegetationInfoByName(PlantNames[i]);
        if (!info || !info->m_lodBatch[0])
        {
            tlog("[error] missing layout vegetation %s", PlantNames[i]);
            continue;
        }
        auto* batch = info->m_lodBatch[0];
        group.bounds = batch->m_type == VegetationType::ModelType
            ? batch->m_model->localAABB() : batch->m_quadMesh->getAabb();
        group.planted = new Foliage(*info);
        group.preview = new Foliage(*info);
        group.planted->m_isPersistent = true;
        group.preview->m_isPersistent = true;
        foliage->addTreeGroup(group.planted);
        foliage->addTreeGroup(group.preview);
        for (const vec3& root : group.roots)
            group.planted->addInstance(plantInstance(root, group.bounds));
    }
}

bool LayoutVegetation::isAvailable(PlantKind kind) const
{
    return m_groups[static_cast<size_t>(kind)].planted != nullptr;
}

void LayoutVegetation::plant(PlantKind kind, const vec3& ground)
{
    auto& group = m_groups[static_cast<size_t>(kind)];
    group.roots.push_back(ground);
    index(ground);
    ++m_revision;
    if (group.planted)
        group.planted->addInstance(plantInstance(ground, group.bounds));
}

void LayoutVegetation::updatePreview(PlantKind kind, const vec3* ground)
{
    for (size_t i = 0; i < m_groups.size(); ++i)
    {
        auto& group = m_groups[i];
        if (!group.preview)
            continue;
        group.preview->clearInstances();
        if (ground && i == static_cast<size_t>(kind))
            group.preview->addInstance(plantInstance(*ground, group.bounds));
    }
}

PlantTarget LayoutVegetation::pick(const Ray& ray, float& maxDistance) const
{
    PlantTarget target;
    for (size_t i = 0; i < m_groups.size(); ++i)
    {
        const auto& group = m_groups[i];
        if (!group.planted)
            continue;
        for (size_t j = 0; j < group.planted->instanceCount(); ++j)
        {
            BoxPickShape box(group.bounds, group.planted->instanceAt(j).transform);
            PickHit hit;
            if (box.hit(ray, hit) && hit.distance < maxDistance)
            {
                maxDistance = hit.distance;
                target = {static_cast<PlantKind>(i), static_cast<int>(j)};
            }
        }
    }
    return target;
}

bool LayoutVegetation::remove(PlantTarget target)
{
    auto& group = m_groups[static_cast<size_t>(target.kind)];
    if (target.index < 0 || static_cast<size_t>(target.index) >= group.roots.size())
        return false;
    group.roots.erase(group.roots.begin() + target.index);
    if (group.planted)
        group.planted->removeInstance(target.index);
    rebuildIndex();
    ++m_revision;
    return true;
}

void LayoutVegetation::index(vec3 point)
{
    m_cells[{int(std::floor(point.x)), int(std::floor(point.z))}].emplace_back(point.x, point.z);
}

void LayoutVegetation::rebuildIndex()
{
    m_cells.clear();
    for (const auto& group : m_groups)
        for (const auto& root : group.roots)
            index(root);
}

bool LayoutVegetation::canPlant(vec3 point, float spacing) const
{
    if (spacing <= 0)
        return true;
    for (int x = int(std::floor(point.x - spacing)); x <= int(std::floor(point.x + spacing)); ++x)
        for (int z = int(std::floor(point.z - spacing)); z <= int(std::floor(point.z + spacing)); ++z)
        {
            auto it = m_cells.find({x, z});
            if (it == m_cells.end())
                continue;
            for (const auto& root : it->second)
            {
                const float dx = root.x - point.x, dz = root.y - point.z;
                if (dx * dx + dz * dz < spacing * spacing - 1.e-6f)
                    return false;
            }
        }
    return true;
}

void LayoutVegetation::rebuild(PlantGroup& group)
{
    ++m_revision;
    if (!group.planted)
        return;
    group.planted->clearInstances();
    for (const auto& root : group.roots)
        group.planted->addInstance(plantInstance(root, group.bounds));
}

void LayoutVegetation::eraseStroke(vec3 start, vec3 end, float radius)
{
    const vec2 delta(end.x - start.x, end.z - start.z);
    const float lengthSq = vec2::DotProduct(delta, delta);
    const unsigned before = m_revision;
    for (auto& group : m_groups)
    {
        auto retained = std::remove_if(group.roots.begin(), group.roots.end(), [&](vec3 point)
        {
            const vec2 offset(point.x - start.x, point.z - start.z);
            const float t = lengthSq > 0 ? std::clamp(vec2::DotProduct(delta, offset) / lengthSq, 0.f, 1.f) : 0.f;
            const vec2 d = offset - delta * t;
            return vec2::DotProduct(d, d) <= radius * radius;
        });
        if (retained != group.roots.end())
        {
            group.roots.erase(retained, group.roots.end());
            rebuild(group);
        }
    }
    if (before != m_revision)
        rebuildIndex();
}

void LayoutVegetation::followSurface(const TerrainEditSystem& terrain, vec3 center, float radius, float reach)
{
    for (auto& group : m_groups)
    {
        bool changed = false;
        for (auto& root : group.roots)
        {
            const float dx = root.x - center.x, dz = root.z - center.z;
            float height;
            if (dx * dx + dz * dz <= radius * radius && std::abs(root.y - center.y) <= reach &&
                terrain.surfaceHeightNear(root, reach, height) && std::abs(height - root.y) > .001f)
            {
                root.y = height;
                changed = true;
            }
        }
        if (changed)
            rebuild(group);
    }
}

void LayoutVegetation::serialize(rapidjson::Value& out, rapidjson::Document::AllocatorType& allocator) const
{
    out.SetObject();
    for (size_t i = 0; i < m_groups.size(); ++i)
    {
        rapidjson::Value plants(rapidjson::kArrayType);
        for (const vec3& root : m_groups[i].roots)
        {
            rapidjson::Value pos(rapidjson::kArrayType);
            pos.PushBack(root.x, allocator).PushBack(root.y, allocator).PushBack(root.z, allocator);
            plants.PushBack(pos, allocator);
        }
        out.AddMember(rapidjson::StringRef(PlantNames[i]), plants, allocator);
    }
}

bool LayoutVegetation::unserialize(const rapidjson::Value& data)
{
    if (!data.IsObject())
        return false;
    std::array<std::vector<vec3>, 2> roots;
    for (size_t i = 0; i < roots.size(); ++i)
    {
        auto found = data.FindMember(PlantNames[i]);
        if (found == data.MemberEnd())
            continue;
        if (!found->value.IsArray())
            return false;
        for (const auto& pos : found->value.GetArray())
        {
            if (!pos.IsArray() || pos.Size() != 3)
                return false;
            for (const auto& coordinate : pos.GetArray())
            {
                if (!coordinate.IsNumber() || !std::isfinite(coordinate.GetFloat()))
                    return false;
            }
            roots[i].emplace_back(pos[0].GetFloat(), pos[1].GetFloat(), pos[2].GetFloat());
        }
    }
    for (size_t i = 0; i < roots.size(); ++i)
    {
        auto& group = m_groups[i];
        group.roots = std::move(roots[i]);
        rebuild(group);
    }
    rebuildIndex();
    return true;
}

} // namespace tzw
