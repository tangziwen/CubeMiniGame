#include "RenderScene.h"

#include "Mesh/Mesh.h"
#include "HiZ.h"
#include "RenderQueues.h"
#include "RenderThread.h"
#include "Technique/MaterialInstance.h"
#include <cassert>
#include <utility>

namespace tzw
{
namespace
{
bool canOcclusionCull(const DrawableRenderProxy& proxy, const DrawableView& view)
{
    const auto& state = proxy.state;
    if (state.outlineEnabled || state.wireframe || state.lines || !proxy.instances.empty()) return false;
    for (const auto& section : proxy.sections)
    {
        const auto* material = section.materialProxy->getMaterial();
        if (g_ResolveDrawPass(state.drawPassMask, material->getDrawPassType(), state.castShadow, view.passes) != DrawPassType::GBuffer ||
            !material->isIsDepthTestEnable() || material->isIsEnableBlend()) return false;
    }
    return !proxy.sections.empty();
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
    m_foliageLevels.clear();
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
    if (m_foliage.empty()) return;
    if (m_foliageLevels.empty() || m_foliageCamera.x != view.cameraPosition.x ||
        m_foliageCamera.y != view.cameraPosition.y || m_foliageCamera.z != view.cameraPosition.z)
    {
        m_foliageCamera = view.cameraPosition;
        m_foliageLevels.clear();
        for (const auto& group : m_foliage)
        {
            for (const auto& instance : group.instances)
            {
                const float distance = view.cameraPosition.distance(instance.transform.getTranslation());
                int level = distance < 35.f ? 0 : (distance < 100.f ? 1 : 2);
                while (level > 0 && group.lods[level].sections.empty()) --level;
                m_foliageLevels.push_back(!group.persistent && distance > 200.f ? -1 : level);
            }
        }
    }

    size_t index = 0;
    for (const auto& group : m_foliage)
    {
        for (const auto& instance : group.instances)
        {
            const int level = m_foliageLevels[index++];
            if (level < 0) continue;
            const auto& lod = group.lods[level];
            if (shadow && !lod.castShadow) continue;
            for (const auto& section : lod.sections)
            {
                const auto pass = g_ResolveDrawPass(DrawPassType::Unset,
                    section.materialProxy->getMaterial()->getDrawPassType(), lod.castShadow, view.passes);
                if (pass != DrawPassType::Unset)
                    queue.m_instancesBatcher.pushInstanceRenderData(section, pass, instance);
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
