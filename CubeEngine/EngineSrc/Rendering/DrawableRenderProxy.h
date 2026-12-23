#pragma once

#include "DrawPass.h"
#include "MeshRenderProxy.h"
#include "RenderViewType.h"
#include "RenderViewData.h"
#include "Mesh/InstanceData.h"
#include "Math/AABB.h"
#include "Math/vec4.h"
#include <memory>
#include <vector>

namespace tzw
{
class Mesh;
class MaterialBinding;
class MaterialRenderProxy;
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
    bool lines = false;
    bool instancing = false;
};

// Bindings are synchronized at frame handoff. Only RenderScene changes view-independent draw state.
struct DrawableRenderProxy
{
    struct Section
    {
        Mesh* mesh;
        MaterialBinding* material;
        std::shared_ptr<MaterialInstance> owner;
        std::shared_ptr<Mesh> meshOwner;
        MeshRenderProxy meshProxy;
        std::shared_ptr<MaterialRenderProxy> materialProxy;
        uint64_t meshRevision = 0;
        bool uploadMesh = false;
    };

    DrawableState state;
    std::vector<Section> sections;
    std::vector<InstanceData> instances;
};

struct GUIRenderProxy
{
    Mesh* mesh = nullptr;
    MaterialInstance* material = nullptr;
    MeshRenderProxy meshProxy;
    std::shared_ptr<MaterialRenderProxy> materialProxy;
    Matrix44 world;
    AABB bounds;
    unsigned int zOrder = 0;
    bool uploadVertices = false;
    std::vector<InstanceData> instances;
};

struct FoliageCluster
{
    AABB bounds;
    AABB origins;
    std::vector<InstanceData> instances;
    std::vector<AABB> instanceBounds;
};

struct FoliageRenderProxy
{
    struct LOD
    {
        std::vector<DrawableRenderProxy::Section> sections;
        bool castShadow = false;
    };
    LOD lods[3];
    std::vector<std::shared_ptr<const FoliageCluster>> clusters;
    bool persistent = false;
};

// A complete, view-independent list of active objects, in scene traversal order.
// Only changed mesh/material bindings travel with the frame.
struct DrawableFrame
{
    struct Entry
    {
        std::shared_ptr<DrawableRenderProxy> proxy;
        DrawableState state;
        std::vector<InstanceData> instances;
    };

    struct Update
    {
        std::shared_ptr<DrawableRenderProxy> proxy;
        std::vector<DrawableRenderProxy::Section> sections;
    };

    void syncResources();
    void clear()
    {
        updates.clear();
        meshUploads.clear();
        entries.clear();
        pointLights.clear();
        foliage.clear();
        gui.clear();
    }

    std::vector<Entry> entries;
    std::vector<Update> updates;
    std::vector<DrawableRenderProxy::Section*> meshUploads;
    std::vector<PointLightRenderProxy> pointLights;
    std::vector<FoliageRenderProxy> foliage;
    std::vector<GUIRenderProxy> gui;
};
}
