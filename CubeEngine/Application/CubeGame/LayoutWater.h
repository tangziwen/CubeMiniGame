#pragma once

#include "Math/Ray.h"
#include "rapidjson/document.h"
#include <vector>

namespace tzw
{
class Node;
class LayoutWater
{
  public:
    struct Pool
    {
        vec3 center;
        float radius;
    };
    explicit LayoutWater(Node* root = nullptr) : m_root(root) {}
    ~LayoutWater();
    LayoutWater(const LayoutWater&) = delete;
    LayoutWater& operator=(const LayoutWater&) = delete;
    bool place(Pool pool);
    int pick(const Ray& ray, float limit) const;
    const Pool* find(int index) const;
    bool remove(int index);
    unsigned revision() const { return m_revision; }
    void serialize(rapidjson::Value& out, rapidjson::Document::AllocatorType& allocator) const;
    bool unserialize(const rapidjson::Value& data);

  private:
    Node* m_root;
    std::vector<Pool> m_pools;
    std::vector<Node*> m_visuals;
    unsigned m_revision = 0;
};
}
