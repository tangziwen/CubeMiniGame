#include "LayoutWater.h"
#include "3D/Primitive/SpherePrimitive.h"
#include "Technique/MaterialPool.h"
#include <cmath>

namespace tzw
{
LayoutWater::~LayoutWater()
{
    while (!m_pools.empty())
        remove(static_cast<int>(m_pools.size()) - 1);
}

bool LayoutWater::place(Pool pool)
{
    if (!(pool.radius > 0 && pool.radius <= 100) || !std::isfinite(pool.center.x) ||
        !std::isfinite(pool.center.y) || !std::isfinite(pool.center.z))
        return false;
    for (const auto& existing : m_pools)
        if (pool.center.distance(existing.center) < .001f && std::abs(pool.radius - existing.radius) < .001f)
            return false;
    m_pools.push_back(pool);
    if (m_root)
    {
        auto* water = new SpherePrimitive(1.f, 48);
        auto* materials = MaterialPool::shared();
        auto* mat = materials->getMaterialByName("LayoutWater");
        if (!mat)
        {
            mat = MaterialInstance::createFromMaterial("TerrainBrush");
            materials->addMaterial("LayoutWater", mat);
        }
        water->setMaterial(mat);
        water->getMaterial()->getShadingParams()->setVar("TU_color", vec4(.055f,.44f,.69f,.74f));
        water->setDrawPassMask(DrawPassType::Transparent);
        water->setCastShadow(false);
        water->setIsHitable(false);
        water->setIsAccpectOcTtree(false);
        water->setScale(pool.radius, .009f, pool.radius);
        water->setPos(pool.center);
        m_root->addChild(water, false);
        m_visuals.push_back(water);
    }
    ++m_revision;
    return true;
}

int LayoutWater::pick(const Ray& ray, float limit) const
{
    if (std::abs(ray.direction().y) < .00001f)
        return -1;
    int hit = -1;
    for (int i = 0; i < int(m_pools.size()); ++i)
    {
        const auto& pool = m_pools[i];
        const float t = (pool.center.y - ray.origin().y) / ray.direction().y;
        if (t > 0 && t <= limit && (ray.origin() + ray.direction() * t).distance(pool.center) <= pool.radius)
        {
            limit = t;
            hit = i;
        }
    }
    return hit;
}

const LayoutWater::Pool* LayoutWater::find(int index) const
{
    return index >= 0 && index < int(m_pools.size()) ? &m_pools[index] : nullptr;
}

bool LayoutWater::remove(int index)
{
    if (!find(index))
        return false;
    if (m_root)
    {
        m_visuals[index]->removeFromParent();
        delete m_visuals[index];
        m_visuals.erase(m_visuals.begin() + index);
    }
    m_pools.erase(m_pools.begin() + index);
    ++m_revision;
    return true;
}

void LayoutWater::serialize(rapidjson::Value& out, rapidjson::Document::AllocatorType& allocator) const
{
    out.SetArray();
    for (const Pool& pool : m_pools)
    {
        rapidjson::Value item(rapidjson::kArrayType);
        item.PushBack(pool.center.x, allocator).PushBack(pool.center.y, allocator)
            .PushBack(pool.center.z, allocator).PushBack(pool.radius, allocator);
        out.PushBack(item, allocator);
    }
}

bool LayoutWater::unserialize(const rapidjson::Value& data)
{
    if (!data.IsArray())
        return false;
    LayoutWater parsed;
    for (const auto& item : data.GetArray())
    {
        if (!item.IsArray() || item.Size() != 4 || !item[0].IsNumber() || !item[1].IsNumber() ||
            !item[2].IsNumber() || !item[3].IsNumber() ||
            !parsed.place({{item[0].GetFloat(), item[1].GetFloat(), item[2].GetFloat()}, item[3].GetFloat()}))
            return false;
    }
    while (!m_pools.empty())
        remove(static_cast<int>(m_pools.size()) - 1);
    for (auto pool : parsed.m_pools)
        place(pool);
    return true;
}
}
