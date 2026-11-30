#include "LayoutVegetation.h"

#include "3D/Model/Model.h"
#include "3D/Vegetation/FoliageSystem.h"
#include "Scene/ScenePickingSystem.h"
#include "Utility/log/Log.h"

#include <cmath>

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
        group.planted = new Foliage(info->vegClassId);
        group.preview = new Foliage(info->vegClassId);
        group.planted->m_isPersistent = true;
        group.preview->m_isPersistent = true;
        foliage->addTreeGroup(group.planted);
        foliage->addTreeGroup(group.preview);
        for (const vec3& root : group.roots)
            group.planted->m_instance.push_back(plantInstance(root, group.bounds));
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
    if (group.planted)
        group.planted->m_instance.push_back(plantInstance(ground, group.bounds));
}

void LayoutVegetation::updatePreview(PlantKind kind, const vec3* ground)
{
    for (size_t i = 0; i < m_groups.size(); ++i)
    {
        auto& group = m_groups[i];
        if (!group.preview)
            continue;
        group.preview->m_instance.clear();
        if (ground && i == static_cast<size_t>(kind))
            group.preview->m_instance.push_back(plantInstance(*ground, group.bounds));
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
        for (size_t j = 0; j < group.planted->m_instance.size(); ++j)
        {
            BoxPickShape box(group.bounds, group.planted->m_instance[j].transform);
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
        group.planted->m_instance.erase(group.planted->m_instance.begin() + target.index);
    return true;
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
        if (group.planted)
        {
            group.planted->m_instance.clear();
            for (const vec3& root : group.roots)
                group.planted->m_instance.push_back(plantInstance(root, group.bounds));
        }
    }
    return true;
}

} // namespace tzw
