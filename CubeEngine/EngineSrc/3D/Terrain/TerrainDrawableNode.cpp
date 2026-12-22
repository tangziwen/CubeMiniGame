#include "TerrainDrawableNode.h"
#include "Rendering/DrawableProxy.h"
#include "../../Mesh/Mesh.h"
#include "../../Technique/MaterialInstance.h"
#include "../../Rendering/RenderCommand.h"
#include "../../Rendering/RenderQueues.h"
#include "../../Base/Camera.h"
#include "../../Scene/Scene.h"
#include "../../Scene/SceneMgr.h"

namespace tzw {

TerrainDrawableNode::TerrainDrawableNode()
    : m_mesh(nullptr)
    , m_material(nullptr)
    , m_revision(0)
    , m_isBound(false)
{
    m_drawableProxy = std::make_shared<DrawableProxy>();
}

void TerrainDrawableNode::bind(const TerrainNodeKey& key, const TerrainRegion& region,
    const std::shared_ptr<Mesh>& mesh, MaterialInstance* material, int revision)
{
    m_proxyDirty = true;
    m_key = key;
    m_region = region;
    m_mesh = mesh;
    m_material = material;
    m_revision = revision;
    m_isBound = true;

    if (m_mesh && !m_mesh->isEmpty())
    {
        setLocalAABB(m_mesh->getAabb());
    }
    else
    {
        AABB aabb;
        aabb.update(region.worldMin(vec3(0.0f, 0.0f, 0.0f), 1.0f));
        aabb.update(region.worldMax(vec3(0.0f, 0.0f, 0.0f), 1.0f));
        setLocalAABB(aabb);
    }

    setPos(vec3(0.0f, 0.0f, 0.0f));
    reCache();
}

void TerrainDrawableNode::unbind()
{
    m_proxyDirty = true;
    m_isBound = false;
    m_mesh = nullptr;
    m_material = nullptr;
    m_revision = 0;
    m_key = TerrainNodeKey();
    m_region = TerrainRegion();
}

bool TerrainDrawableNode::isBoundTo(const TerrainNodeKey& key, int revision) const
{
    return m_isBound && m_key == key && m_revision == revision;
}

void TerrainDrawableNode::setDebugWireframeEnabled(bool enabled)
{
    m_debugWireframeEnabled = enabled;
}

bool TerrainDrawableNode::isDebugWireframeEnabled() const
{
    return m_debugWireframeEnabled;
}

Mesh* TerrainDrawableNode::getMesh()
{
    return m_mesh.get();
}

Mesh* TerrainDrawableNode::getMesh(int index)
{
    if (index == 0)
        return m_mesh.get();
    return nullptr;
}

int TerrainDrawableNode::getMeshCount()
{
    return m_mesh ? 1 : 0;
}

bool TerrainDrawableNode::getIsAccpectOcTtree() const
{
    return m_isBound && m_mesh && !m_mesh->isEmpty();
}

bool TerrainDrawableNode::readyToDraw() const
{
    return m_isBound && m_mesh && !m_mesh->isEmpty() && m_material &&
        m_mesh->getIndexBuf() && m_mesh->getIndexBuf()->bufferId();
}

void TerrainDrawableNode::syncRenderProxy(DrawableFrame& frame)
{
    if (!getIsVisible() || !readyToDraw()) return;
    auto& state = captureProxyState(frame);
    // Terrain vertices already use world coordinates.
    state.world.setToIdentity();
    state.wireframe = m_debugWireframeEnabled;
    if (!m_proxyDirty) return;

    auto& update = frame.updates.emplace_back();
    update.proxy = m_drawableProxy;
    update.sections.push_back({m_mesh.get(), m_material, m_material->weak_from_this().lock(), m_mesh});
    m_proxyDirty = false;
}

void TerrainDrawableNode::submitDrawCmd(DrawPassTypeMask drawPassMask, RenderQueue* queues, int requirementArg)
{
    if (!readyToDraw()) return;
    const DrawPassTypeMask drawPass = getDrawPassForRequest(m_material, drawPassMask);
    if (drawPass == DrawPassType::Unset) return;

    RenderCommand command(m_mesh.get(), m_material, this, drawPass);
    setUpTransFormation(command.m_transInfo);
    command.setPrimitiveType(RenderCommand::PrimitiveType::TRIANGLES);
    if (m_debugWireframeEnabled)
    {
        command.addDrawPass(DrawPassType::DebugLayer);
    }
    queues->addRenderCommand(command, requirementArg);
}

void TerrainDrawableNode::setUpTransFormation(TransformationInfo& info)
{
    auto currCam = g_GetCurrScene()->defaultCamera();
    info.m_projectMatrix = currCam->projection();
    info.m_viewMatrix = currCam->getViewMatrix();
    Matrix44 mat;
    mat.setToIdentity();
    info.m_worldMatrix = mat;
}

} // namespace tzw
