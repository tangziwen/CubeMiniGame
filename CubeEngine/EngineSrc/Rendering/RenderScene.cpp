#include "RenderScene.h"

#include "RenderQueues.h"
#include "Technique/Material.h"
#include <utility>

namespace tzw
{
void RenderScene::applyUpdates(DrawableFrame& frame)
{
    // Reconcile membership once, including removals and scene switches. A proxy
    // outside every camera still participates and keeps its section bindings.
    m_drawables.resize(frame.entries.size());
    for (size_t i = 0; i < frame.entries.size(); ++i)
    {
        const auto& entry = frame.entries[i];
        if (m_drawables[i] != entry.proxy) m_drawables[i] = entry.proxy;
        entry.proxy->state = entry.state;
    }
    for (auto& update : frame.updates)
        update.proxy->sections = std::move(update.sections);
    frame.updates.clear();
}

void RenderScene::clear()
{
    m_drawables.clear();
}

void RenderScene::collect(const DrawableView& view, RenderQueue& queue) const
{
    if (m_drawables.empty()) return;

    // Merge in traversal order even when different views reject different
    // proxies. Legacy commands can include transparent and multi-section draws.
    auto& commands = queue.m_merged;
    auto& legacy = queue.m_fullList;
    commands.reserve(legacy.size() + m_drawables.size());
    size_t next = 0;
    const bool shadow = view.type == RenderViewType::Shadow;
    AABB range = view.shadowRange;
    for (size_t i = 0; i < m_drawables.size(); ++i)
    {
        const auto& proxy = m_drawables[i];
        const auto& state = proxy->state;
        if (!(state.viewMask & renderViewTypeToMask(view.type))) continue;
        if (shadow)
        {
            vec3 overlap;
            if (state.direct || !state.castShadow || !range.isIntersect(state.bounds, overlap)) continue;
        }
        else if (!state.direct && view.frustum.isOutOfFrustum(state.bounds)) continue;

        while (next < queue.m_precedingProxies.size() && queue.m_precedingProxies[next] <= i)
            commands.emplace_back(std::move(legacy[next++]));

        for (const auto& section : proxy->sections)
        {
            auto mask = g_ResolveDrawPass(state.drawPassMask, section.material->getMaterial()->getDrawPassType(),
                state.castShadow, view.passes);
            if (mask == DrawPassType::Unset) continue;
            if (state.wireframe) mask |= DrawPassType::DebugLayer;
            MaterialBinding* material = shadow ? view.shadowMaterial : section.material;
            commands.emplace_back(section.mesh, material, nullptr, mask);
            auto& command = commands.back();
            command.retainResources(section.meshOwner, shadow ? nullptr : section.owner);
            command.m_transInfo.m_worldMatrix = state.world;
            command.m_transInfo.m_viewMatrix = view.view;
            command.m_transInfo.m_projectMatrix = view.projection;
            command.m_transInfo.tint = state.tint;
            command.setOutlineEnabled(state.outlineEnabled);
            command.setOutlineColor(state.outlineColor);
        }
    }
    while (next < legacy.size()) commands.emplace_back(std::move(legacy[next++]));
    legacy.swap(commands);
    commands.clear();
    queue.m_precedingProxies.clear();
}
}
