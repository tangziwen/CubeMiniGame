#pragma once

#include "DrawPass.h"
#include "RenderViewType.h"
#include "Math/AABB.h"
#include "Math/vec4.h"
#include <memory>
#include <vector>

namespace tzw
{
class Mesh;
class MaterialBinding;
class MaterialInstance;

struct DrawableState
{
    Matrix44 world;
    AABB bounds;
    vec4 tint;
    vec4 outlineColor;
    DrawPassTypeMask drawPassMask = DrawPassType::Unset;
    uint32_t viewMask = 0;
    bool outlineEnabled = false;
    bool castShadow = false;
    bool direct = false;
    bool wireframe = false;
};

// The producer holds an opaque handle. Only RenderScene reads or changes its contents.
struct DrawableProxy
{
    struct Section
    {
        Mesh* mesh;
        MaterialBinding* material;
        std::shared_ptr<MaterialInstance> owner;
        std::shared_ptr<Mesh> meshOwner;
    };

    DrawableState state;
    std::vector<Section> sections;
};

// A complete, view-independent list of active objects, in scene traversal order.
// Only changed mesh/material bindings travel with the frame.
struct DrawableFrame
{
    struct Entry
    {
        std::shared_ptr<DrawableProxy> proxy;
        DrawableState state;
    };

    struct Update
    {
        std::shared_ptr<DrawableProxy> proxy;
        std::vector<DrawableProxy::Section> sections;
    };

    void clear()
    {
        updates.clear();
        entries.clear();
    }

    std::vector<Entry> entries;
    std::vector<Update> updates;
};
}
