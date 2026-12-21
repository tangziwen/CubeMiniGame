#pragma once

#include "DrawPass.h"
#include "Math/Matrix44.h"
#include "Math/vec4.h"
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace tzw
{
class Mesh;
class MaterialBinding;
class MaterialInstance;

// The model keeps a stable handle. Only the render thread reads or replaces
// sections. Asset caches own shared resources. Local overrides carry a lease.
struct DrawableProxy
{
    struct Section
    {
        Mesh* mesh;
        MaterialBinding* material;
        std::shared_ptr<MaterialInstance> owner;
    };

    std::vector<Section> sections;
};

// One snapshot per visible proxy, shared by scene views and shadow cascades.
// A view selects draws independently and never reads the source Node.
struct DrawableFrameData
{
    std::shared_ptr<DrawableProxy> proxy;
    Matrix44 world;
    vec4 tint;
    vec4 outlineColor;
    DrawPassTypeMask drawPassMask = DrawPassType::Unset;
    bool outlineEnabled = false;
    bool castShadow = false;
};

struct DrawableFrame
{
    struct Update
    {
        std::shared_ptr<DrawableProxy> proxy;
        std::vector<DrawableProxy::Section> sections;
    };

    void clear()
    {
        updates.clear();
        visible.clear();
    }

    void applyUpdates()
    {
        for (Update& update : updates)
            update.proxy->sections = std::move(update.sections);
        updates.clear();
    }

    std::vector<Update> updates;
    // Element addresses survive rehashing. Clear only after all views resolve.
    std::unordered_map<const DrawableProxy*, DrawableFrameData> visible;
};
}
