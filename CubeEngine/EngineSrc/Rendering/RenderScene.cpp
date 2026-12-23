#include "RenderScene.h"

#include "Mesh/Mesh.h"
#include "HiZ.h"
#include "RenderQueues.h"
#include "RenderThread.h"
#include "Technique/MaterialInstance.h"
#include <algorithm>
#include <cassert>
#include <utility>

namespace tzw
{
namespace
{
bool isOccludable(const DrawableRenderProxy::Section& section, DrawPassTypeMask mask, bool castShadow,
    const DrawableView& view)
{
    const auto* material = section.materialProxy->getMaterial();
    const auto pass = g_ResolveDrawPass(mask, material->getDrawPassType(), castShadow, view.passes);
    return pass == DrawPassType::GBuffer && material->isIsDepthTestEnable() && !material->isIsEnableBlend();
}

bool canOcclusionCull(const DrawableRenderProxy& proxy, const DrawableView& view)
{
    const auto& state = proxy.state;
    if (state.outlineEnabled || state.wireframe || state.lines || !proxy.instances.empty()) return false;
    for (const auto& section : proxy.sections)
        if (!isOccludable(section, state.drawPassMask, state.castShadow, view)) return false;
    return !proxy.sections.empty();
}

bool canOcclusionCull(const FoliageRenderProxy& group, const DrawableView& view)
{
    for (const auto& lod : group.lods)
        for (const auto& section : lod.sections)
            if (!isOccludable(section, DrawPassType::Unset, lod.castShadow, view)) return false;
    return true;
}

int foliageLevel(const FoliageRenderProxy& group, float distanceSquared)
{
    if (!group.persistent && distanceSquared > 200.f * 200.f) return -1;
    int level = distanceSquared < 35.f * 35.f ? 0 : (distanceSquared < 100.f * 100.f ? 1 : 2);
    while (level > 0 && group.lods[level].sections.empty()) --level;
    return level;
}

float farthestDistanceSquared(const AABB& bounds, const vec3& position)
{
    const vec3 a = bounds.min() - position;
    const vec3 b = bounds.max() - position;
    return std::max(a.x * a.x, b.x * b.x) + std::max(a.y * a.y, b.y * b.y) + std::max(a.z * a.z, b.z * b.z);
}
}

void MeshRenderProxy::sync(Mesh* mesh)
{
    vertexBuffer = mesh->getArrayBuf()->bufferId();
    indexBuffer = mesh->getIndexBuf()->bufferId();
    indexCount = static_cast<uint32_t>(mesh->getIndicesSize());
}

void DrawableFrame::syncResources()
{
    // Replaced sections stay alive through playback of the previous frame.
    for (auto& update : updates)
        update.proxy->sections = std::move(update.sections);
    updates.clear();

    meshUploads.clear();
    MaterialBinding* lastMaterial = nullptr;
    const std::shared_ptr<MaterialRenderProxy>* lastProxy = nullptr;
    auto syncMaterial = [&](MaterialBinding* material, std::shared_ptr<MaterialRenderProxy>& proxy)
    {
        if (material != lastMaterial)
        {
            lastMaterial = material;
            lastProxy = &material->syncRenderProxy();
        }
        if (proxy != *lastProxy) proxy = *lastProxy;
    };
    auto syncSection = [&](DrawableRenderProxy::Section& section)
    {
        syncMaterial(section.material, section.materialProxy);
        if (section.meshRevision != section.mesh->bufferRevision())
        {
            section.meshProxy.sync(section.mesh);
            section.meshRevision = section.mesh->bufferRevision();
        }
        if (section.uploadMesh && !section.meshProxy.indexBuffer) meshUploads.push_back(&section);
    };
    for (auto& entry : entries)
        for (auto& section : entry.proxy->sections)
            syncSection(section);
    for (auto& group : foliage)
        for (auto& lod : group.lods)
            for (auto& section : lod.sections)
                syncSection(section);
    for (auto& item : gui)
    {
        if (item.uploadVertices) item.mesh->submitVBO();
        item.meshProxy.sync(item.mesh);
        syncMaterial(item.material, item.materialProxy);
    }
}

void RenderScene::applyUpdates(DrawableFrame& frame)
{
    // Entries own these sections. Only newly published, immutable meshes need an upload.
    for (auto* section : frame.meshUploads)
    {
        if (!section->mesh->getIndexBuf()->bufferId()) section->mesh->submit();
        section->meshProxy.sync(section->mesh);
        section->meshRevision = section->mesh->bufferRevision();
    }
    frame.meshUploads.clear();
    m_directDrawList.clear();
    m_drawables.clear();
    for (auto& entry : frame.entries)
    {
        auto& list = entry.state.direct ? m_directDrawList : m_drawables;
        list.push_back(entry.proxy);
        entry.proxy->state = entry.state;
        entry.proxy->instances = std::move(entry.instances);
    }
    m_pointLights = std::move(frame.pointLights);
    m_foliage = std::move(frame.foliage);
    m_gui = std::move(frame.gui);
}

void RenderScene::clear()
{
    m_directDrawList.clear();
    m_drawables.clear();
    m_pointLights.clear();
    m_foliage.clear();
    m_gui.clear();
}

void RenderScene::collect(const DrawableView& view, RenderQueue& queue) const
{
    assert(IS_IN_RENDER_THREAD());
    queue.clearCommands();
    if (view.passes == DrawPassType::Unset) return;

    if (view.type == RenderViewType::Shadow)
        collectShadowView(view, queue);
    else
        collectSceneView(view, queue);
    collectFoliage(view, queue);
    generateInstancedDrawCall(view, queue);
}

void RenderScene::collectSceneDirectDraw(const DrawableView& view, RenderQueue& queue) const
{
    const uint32_t mask = renderViewTypeToMask(RenderViewType::Scene);
    for (const auto& proxy : m_directDrawList)
        if (proxy->state.viewMask & mask) submitDrawCmd(*proxy, view, queue);
}

void RenderScene::collectSceneView(const DrawableView& view, RenderQueue& queue) const
{
    collectSceneDirectDraw(view, queue);
    const uint32_t mask = renderViewTypeToMask(RenderViewType::Scene);
    for (const auto& proxy : m_drawables)
    {
        const auto& state = proxy->state;
        if (!(state.viewMask & mask)) continue;
        if (view.frustum.isOutOfFrustum(state.bounds)) continue;
        if (view.hiZ && canOcclusionCull(*proxy, view) && view.hiZ->shouldCull(proxy)) continue;
        submitDrawCmd(*proxy, view, queue);
    }
}

void RenderScene::collectShadowView(const DrawableView& view, RenderQueue& queue) const
{
    const uint32_t mask = renderViewTypeToMask(RenderViewType::Shadow);
    AABB range = view.shadowRange;
    for (const auto& proxy : m_drawables)
    {
        const auto& state = proxy->state;
        if (!state.castShadow || !(state.viewMask & mask)) continue;
        vec3 overlap;
        if (range.isIntersect(state.bounds, overlap))
            submitDrawCmd(*proxy, view, queue);
    }
}

void RenderScene::submitDrawCmd(const DrawableRenderProxy& proxy, const DrawableView& view, RenderQueue& queue) const
{
    const auto& state = proxy.state;
    const bool shadow = view.type == RenderViewType::Shadow;
    for (const auto& section : proxy.sections)
    {
        auto mask = g_ResolveDrawPass(state.drawPassMask, section.materialProxy->getMaterial()->getDrawPassType(),
            state.castShadow, view.passes);
        if (mask == DrawPassType::Unset) continue;
        if (state.wireframe) mask |= DrawPassType::DebugLayer;
        if (state.instancing)
        {
            InstanceData instance{};
            instance.transform = state.world;
            instance.extraInfo = state.tint;
            queue.m_instancesBatcher.pushInstanceRenderData(section, mask, instance);
            continue;
        }

        const bool instanced = !proxy.instances.empty();
        MaterialBinding* material = section.materialProxy.get();
        if (shadow) material = instanced ? view.shadowInstancedMaterial : view.shadowMaterial;
        RenderCommand command(section.mesh, material, mask);
        command.m_meshProxy = section.meshProxy;
        command.retainResources(section.meshOwner, shadow ? nullptr : section.materialProxy);
        command.m_transInfo.m_worldMatrix = state.world;
        command.m_transInfo.m_viewMatrix = view.view;
        command.m_transInfo.m_projectMatrix = view.projection;
        command.m_transInfo.tint = state.tint;
        command.setOutlineEnabled(state.outlineEnabled);
        command.setOutlineColor(state.outlineColor);
        if (state.lines) command.setPrimitiveType(RenderCommand::PrimitiveType::Lines);
        if (instanced)
        {
            command.setBatchType(RenderCommand::RenderBatchType::Instanced);
            command.setInstancedMesh(queue.m_instancesBatcher.submitInstanced(section.mesh, proxy.instances));
        }
        queue.addRenderCommand(command);
    }
}

void RenderScene::collectFoliage(const DrawableView& view, RenderQueue& queue) const
{
    const bool shadow = view.type == RenderViewType::Shadow;
    for (const auto& group : m_foliage)
    {
        const bool occlusion = !shadow && view.hiZ && canOcclusionCull(group, view);
        if (shadow && !group.lods[0].castShadow && !group.lods[1].castShadow && !group.lods[2].castShadow)
            continue;

        auto submit = [&](int level, const InstanceData* instances, size_t count)
        {
            const auto& lod = group.lods[level];
            if (shadow && !lod.castShadow) return;
            for (const auto& section : lod.sections)
            {
                const auto pass = g_ResolveDrawPass(DrawPassType::Unset,
                    section.materialProxy->getMaterial()->getDrawPassType(), lod.castShadow, view.passes);
                if (pass != DrawPassType::Unset)
                    queue.m_instancesBatcher.pushInstanceRenderData(section, pass, instances, count);
            }
        };

        for (const auto& cluster : group.clusters)
        {
            bool inside;
            if (view.frustum.isOutOfFrustum(cluster->bounds, &inside)) continue;
            const int nearest = foliageLevel(group, cluster->origins.distanceSquaredToPoint(view.cameraPosition));
            if (nearest < 0) continue;
            if (occlusion && view.hiZ->shouldCull(cluster)) continue;

            // The LOD thresholds use instance origins, not the extents of the meshes.
            const int farthest = foliageLevel(group, farthestDistanceSquared(cluster->origins, view.cameraPosition));
            const bool uniform = nearest == farthest;
            if (uniform && shadow && !group.lods[nearest].castShadow) continue;
            if (uniform && inside)
            {
                submit(nearest, cluster->instances.data(), cluster->instances.size());
                continue;
            }
            for (size_t i = 0; i < cluster->instances.size(); ++i)
            {
                if (!inside && view.frustum.isOutOfFrustum(cluster->instanceBounds[i])) continue;
                const auto& instance = cluster->instances[i];
                const int level = uniform ? nearest : foliageLevel(group,
                    (instance.transform.getTranslation() - view.cameraPosition).squaredLength());
                if (level >= 0) submit(level, &instance, 1);
            }
        }
    }
}

void RenderScene::generateInstancedDrawCall(const DrawableView& view, RenderQueue& queue) const
{
    const bool shadow = view.type == RenderViewType::Shadow;
    for (const auto& batch : queue.m_instancesBatcher.batches())
    {
        const auto& section = batch.section;
        MaterialBinding* material = shadow ? view.shadowInstancedMaterial : section.materialProxy.get();
        RenderCommand command(section.mesh, material, batch.drawPassMask);
        command.m_meshProxy = section.meshProxy;
        command.retainResources(section.meshOwner, shadow ? nullptr : section.materialProxy);
        command.setBatchType(RenderCommand::RenderBatchType::Instanced);
        command.setInstancedMesh(queue.m_instancesBatcher.submitInstanced(section.mesh, batch.instances));
        command.m_transInfo.m_worldMatrix.setToIdentity();
        command.m_transInfo.m_viewMatrix = view.view;
        command.m_transInfo.m_projectMatrix = view.projection;
        queue.addRenderCommand(command);
    }
}

void RenderScene::collectPointLights(const DrawableView& view, std::vector<PointLightRenderProxy>& lights) const
{
    lights.clear();
    if (view.passes == DrawPassType::Unset) return;
    for (const auto& light : m_pointLights)
        if (!view.frustum.isOutOfFrustum(light.bounds)) lights.push_back(light);
}

void RenderScene::collectUICommands(const DrawableView& view, const vec2& size, RenderQueue& queue) const
{
    assert(IS_IN_RENDER_THREAD());
    queue.clearCommands();
    if (view.passes == DrawPassType::Unset) return;
    for (const auto& proxy : m_gui)
    {
        const bool instanced = !proxy.instances.empty();
        if (!instanced && (proxy.bounds.min().x > size.x || proxy.bounds.min().y > size.y ||
            proxy.bounds.max().x < 0 || proxy.bounds.max().y < 0)) continue;

        RenderCommand command(proxy.mesh, proxy.materialProxy.get(), DrawPassType::GUI);
        command.m_meshProxy = proxy.meshProxy;
        command.retainResources(nullptr, proxy.materialProxy);
        command.m_transInfo.m_worldMatrix = proxy.world;
        command.m_transInfo.m_viewMatrix = view.view;
        command.m_transInfo.m_projectMatrix = view.projection;
        command.setZorder(proxy.zOrder);
        if (instanced)
        {
            command.setBatchType(RenderCommand::RenderBatchType::Instanced);
            command.setInstancedMesh(queue.m_instancesBatcher.submitInstanced(proxy.mesh, proxy.instances));
        }
        queue.addRenderCommand(command);
    }
}
}
