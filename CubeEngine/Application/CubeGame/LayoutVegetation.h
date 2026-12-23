#ifndef TZW_LAYOUT_VEGETATION_H
#define TZW_LAYOUT_VEGETATION_H

#include "Math/AABB.h"
#include "rapidjson/document.h"

#include <array>
#include <map>
#include <vector>

namespace tzw {

class Foliage;
class TerrainEditSystem;
class Ray;

enum class PlantKind { Tree, Grass };

struct PlantTarget
{
    PlantKind kind = PlantKind::Tree;
    int index = -1;
};

class LayoutVegetation
{
public:
    LayoutVegetation() = default;
    LayoutVegetation(const LayoutVegetation&) = delete;
    LayoutVegetation& operator=(const LayoutVegetation&) = delete;
    ~LayoutVegetation();

    unsigned revision() const { return m_revision; }
    void initVisuals();
    bool isAvailable(PlantKind kind) const;
    void plant(PlantKind kind, const vec3& ground);
    bool canPlant(vec3 point, float spacing) const;
    void eraseStroke(vec3 start, vec3 end, float radius);
    void followSurface(const TerrainEditSystem& terrain, vec3 center, float radius, float reach);
    void updatePreview(PlantKind kind, const vec3* ground);
    PlantTarget pick(const Ray& ray, float& maxDistance) const;
    bool remove(PlantTarget target);
    void serialize(rapidjson::Value& out, rapidjson::Document::AllocatorType& allocator) const;
    bool unserialize(const rapidjson::Value& data);

private:
    struct PlantGroup
    {
        std::vector<vec3> roots;
        Foliage* planted = nullptr;
        Foliage* preview = nullptr;
        AABB bounds;
    };
    void rebuild(PlantGroup& group);
    void index(vec3 point);
    void rebuildIndex();
    std::map<std::pair<int,int>, std::vector<vec2>> m_cells;
    unsigned m_revision = 0;
    std::array<PlantGroup, 2> m_groups;
};

} // namespace tzw

#endif // TZW_LAYOUT_VEGETATION_H
