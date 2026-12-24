#include "SceneryVisuals.h"
#include "Editor/SceneryGizmo.h"
#include "3D/Model/Model.h"
#include "3D/Primitive/CubePrimitive.h"
#include "3D/Primitive/CylinderPrimitive.h"
#include "3D/Primitive/LinePrimitive.h"
#include "3D/Primitive/RightPrismPrimitive.h"
#include "Scene/SceneMgr.h"
#include "Technique/MaterialPool.h"
#include "Texture/TextureMgr.h"
#include "Utility/file/Tfile.h"
#include <algorithm>

namespace tzw
{
namespace
{
Mesh* unitMesh(const std::string& shape)
{
    auto* pool = MaterialPool::shared();
    const std::string key = "Scenery/" + shape;
    Mesh* mesh = pool->getMeshByName(key);
    if (!mesh)
    {
        if (shape == "Cylinder")
            mesh = CylinderPrimitive(.5f, .5f, 1).getMesh();
        else if (shape == "Wedge")
            mesh = RightPrismPrimitive(1, 1, 1, false).getMesh();
        else
            mesh = CubePrimitive(1, 1, 1, false).getMesh();
        pool->addMesh(key, mesh);
    }
    return mesh;
}

class SceneryShape : public Drawable3D
{
  public:
    explicit SceneryShape(const std::string& shape) : m_mesh(unitMesh(shape))
    {
        setCamera(g_GetCurrScene()->defaultCamera());
        setLocalAABB(m_mesh->getAabb());
    }
    Mesh* getMesh() override { return m_mesh; }
    Mesh* getMesh(int) override { return m_mesh; }

  private:
    Mesh* m_mesh;
};

MaterialInstance* previewSurface(SceneryPreview style)
{
    const char* key = style == SceneryPreview::Blocked ? "Scenery/Blocked" :
                      style == SceneryPreview::Snapped ? "Scenery/Attached" : "Scenery/Ghost";
    auto* pool = MaterialPool::shared();
    if (auto* cached = pool->getMaterialByName(key))
        return cached;
    auto* mat = MaterialInstance::createFromMaterial("TerrainBrush");
    if (style == SceneryPreview::Blocked)
    {
        // Keep the warning visible inside existing parts, including bright platforms.
        mat->ensureUniqueMaterial()->setIsDepthTestEnable(false);
        mat->setVar("TU_color", vec4(1.f,.006f,.012f,.94f));
    }
    else
        mat->setVar("TU_color", style == SceneryPreview::Snapped ? vec4(1,.72f,.1f,.65f) : vec4(.2f,.91f,.78f,.52f));
    pool->addMaterial(key, mat);
    return mat;
}

MaterialInstance* surface(const SceneryDefinition& def, size_t pieceIndex, int material, int tint)
{
    static const char* textures[] = {"Texture/BuiltInTexture/defaultBaseColor.png",
        "Texture/wood-veneer1-ue/wood-veneer1-albedo.png", "Texture/concrete3-Unity2-1/concrete3-albedo.png",
        "Texture/redbricks2b-Unreal-Engine/redbricks2b-albedo.png"};
    static const vec3 colors[] = {{1,1,1}, {.86f,.26f,.15f}, {.19f,.43f,.7f}, {.22f,.55f,.31f},
                                  {.97f,.67f,.22f}, {.19f,.2f,.22f}};
    std::string key = "Scenery/" + def.id + "/" + std::to_string(pieceIndex) + "/" +
                      std::to_string(material) + "/" + std::to_string(tint);
    auto* pool = MaterialPool::shared();
    if (auto* cached = pool->getMaterialByName(key))
        return cached;
    auto* mat = MaterialInstance::createFromMaterial("ModelStd");
    const auto& piece = def.pieces[pieceIndex];
    mat->setVar("TU_color", vec4(piece.color * colors[tint], 1));
    mat->setTex("DiffuseMap", TextureMgr::shared()->getByPath(textures[material], true));
    pool->addMaterial(key, mat);
    return mat;
}

void applySurface(Drawable3D* shape, MaterialInstance* mat)
{
    if (auto* model = dynamic_cast<Model*>(shape))
    {
        for (auto* mesh : model->getMeshList())
            model->setSlotMaterial(mesh->getMatIndex(), mat);
    }
    else
        shape->setMaterial(mat);
}

Node* createVisual(Node* parent, const SceneryDefinition& def, int material, int tint, MaterialInstance* preview = nullptr)
{
    Node* root = new Node();
    parent->addChild(root, false);
    for (size_t i = 0; i < def.pieces.size(); ++i)
    {
        const SceneryPiece& piece = def.pieces[i];
        Drawable3D* shape = nullptr;
        if (!piece.model.empty() && Tfile::shared()->isExist(piece.model))
        {
            Model* model = Model::create(piece.model, true);
            const AABB box = model->localAABB();
            vec3 extent = box.max() - box.min();
            for (int axis = 0; axis < 3; ++axis)
                extent[axis] = std::max(.0001f, extent[axis]);
            const vec3 scale = piece.size / extent;
            model->setScale(scale);
            model->setPos(piece.center - (box.min() + box.max()) * .5f * scale);
            shape = model;
        }
        else
        {
            shape = new SceneryShape(piece.shape);
            if (piece.shape == "Cylinder")
            {
                shape->setScale(piece.size.x, piece.size.z, piece.size.y);
                shape->setRotateE(-90, 0, 0);
            }
            else
                shape->setScale(piece.size);
            shape->setPos(piece.center);
        }
        applySurface(shape, preview ? preview : surface(def, i, material, tint));
        shape->setCastShadow(!preview);
        shape->setIsHitable(false);
        shape->setIsAccpectOcTtree(false);
        if (preview)
            shape->setDrawPassMask(DrawPassType::Transparent);
        root->addChild(shape, false);
    }
    return root;
}

LinePrimitive* createLines(Node* root)
{
    auto* lines = new LinePrimitive();
    lines->setIsAccpectOcTtree(false);
    lines->setIsHitable(false);
    root->addChild(lines, false);
    return lines;
}

void includePieces(AABB& bounds, const SceneryDefinition& def, SceneryPose local)
{
    for (const auto& piece : def.pieces)
        for (int corner = 0; corner < 8; ++corner)
        {
            const vec3 sign(corner & 1 ? .5f : -.5f, corner & 2 ? .5f : -.5f, corner & 4 ? .5f : -.5f);
            bounds.update(local.transform(piece.center + piece.size * sign));
        }
}

void appendBox(LinePrimitive& lines, const AABB& bounds, SceneryPose origin, vec3 color = {1.f,.69f,.08f},
               bool topOnly = false)
{
    const vec3 padding(topOnly ? 0.f : .025f);
    vec3 low = bounds.min() - padding, high = bounds.max() + padding;
    for (int corner = 0; corner < 8; ++corner)
    {
        if (topOnly && !(corner & 2))
            continue;
        vec3 start(corner & 1 ? high.x : low.x, corner & 2 ? high.y : low.y, corner & 4 ? high.z : low.z);
        for (int axis = 0; axis < 3; ++axis)
        {
            if (corner & (1 << axis))
                continue;
            vec3 end = start;
            end[axis] = high[axis];
            lines.append(origin.transform(start), origin.transform(end), color);
        }
    }
}

void applyPose(Node* visual, SceneryPose pose)
{
    visual->setPos(pose.position);
    visual->setRotateE(0, pose.yaw, 0);
}
}

SceneryVisuals::SceneryVisuals(Node* parent) : m_root(new Node())
{
    parent->addChild(m_root, false);
}

SceneryVisuals::~SceneryVisuals()
{
    // Release the subtree before the world clears its child lists on unload.
    m_root->removeFromParent();
    delete m_root;
}

void SceneryVisuals::update(const ScenerySystem& system, const std::vector<int>& highlighted)
{
    const bool changed = m_revision != system.revision();
    if (!changed && highlighted == m_highlighted)
        return;
    if (changed)
    {
        for (auto it = m_objects.begin(); it != m_objects.end();)
        {
            if (system.find(it->first))
            {
                ++it;
                continue;
            }
            it->second->removeFromParent();
            delete it->second;
            it = m_objects.erase(it);
        }
    }
    // One frame per selection makes whole-group deletion distinguishable from a single part.
    std::map<int, AABB> bounds;
    m_highlighted = highlighted;
    m_revision = system.revision();
    for (const auto& [id, node] : system.nodes())
    {
        if (node.isGroup())
            continue;
        Node*& visual = m_objects[id];
        if (!visual)
            visual = createVisual(m_root, *system.findDefinition(node.definition), node.material, node.tint);
        if (changed)
            applyPose(visual, system.worldPose(id));
        const bool whole = node.parent && std::find(highlighted.begin(), highlighted.end(), node.parent) != highlighted.end();
        const bool selected = whole || std::find(highlighted.begin(), highlighted.end(), id) != highlighted.end();
        if (selected)
            includePieces(bounds[whole ? node.parent : id], *system.findDefinition(node.definition),
                          whole ? node.local : SceneryPose{});
        for (size_t i = 0; i < visual->getChildrenAmount(); ++i)
            static_cast<Drawable3D*>(visual->getChildByIndex(i))->setOutlineEnabled(selected);
    }
    if (!bounds.empty())
    {
        if (!m_selection)
            m_selection = createLines(m_root);
        m_selection->clear();
        m_selectionTop = bounds.begin()->second.max().y;
        for (const auto& [id, box] : bounds)
            appendBox(*m_selection, box, system.worldPose(id));
        m_selection->initBuffer();
    }
    if (m_selection)
        m_selection->setIsVisible(!bounds.empty());
}

void SceneryVisuals::updatePreview(const ScenerySystem& system, const SceneryDefinition* def, int source,
                                   SceneryPose pose, SceneryPreview style)
{
    if (m_footprint)
        m_footprint->setIsVisible(false);
    const auto* original = system.find(source);
    if (!def && !original)
    {
        if (m_preview)
            m_preview->setIsVisible(false);
        return;
    }
    if (!m_preview || (def && m_previewId != def->id) || source != m_previewSource ||
        (source && m_previewRevision != system.revision()))
    {
        if (m_preview)
        {
            m_preview->removeFromParent();
            delete m_preview;
        }
        m_preview = new Node();
        m_root->addChild(m_preview, false);
        auto* mat = previewSurface(style);
        auto add = [&](const std::string& id, SceneryPose local)
        {
            applyPose(createVisual(m_preview, *system.findDefinition(id), 0, 0, mat), local);
        };
        if (original && original->isGroup())
        {
            for (const auto& [id, child] : system.nodes())
                if (child.parent == source)
                    add(child.definition, child.local);
        }
        else if (def && def->isTemplate())
        {
            for (const auto& member : def->members)
                add(member.definition, member.local);
        }
        else
            add(original ? original->definition : def->id, {});
        if (def && def->trackKit && !source)
        {
            SceneryDefinition rails;
            rails.id = def->id + "_rail_preview";
            for (float z : def->stationEdges)
                for (float dz : {-.34f,.34f})
                    rails.pieces.push_back({"Box",{def->halfLength*2,.06f,.055f},{0,.08f,z+dz},{.7f,.8f,.9f}});
            createVisual(m_preview, rails, 0, 0, mat);
        }
        m_previewSource = source;
        m_previewRevision = system.revision();
        m_previewId = def ? def->id : "";
    }
    else if (m_previewStyle != style)
    {
        // Crossing a placement boundary only changes the material, not the geometry.
        auto* mat = previewSurface(style);
        for (size_t i = 0; i < m_preview->getChildrenAmount(); ++i)
        {
            auto* part = m_preview->getChildByIndex(i);
            for (size_t j = 0; j < part->getChildrenAmount(); ++j)
                applySurface(static_cast<Drawable3D*>(part->getChildByIndex(j)), mat);
        }
    }
    m_previewStyle = style;
    m_preview->setIsVisible(true);
    applyPose(m_preview, pose);
}

void SceneryVisuals::updateFootprint(const SceneryDefinition& def, const std::vector<SceneryPose>& poses,
                                     SceneryPose end, const std::vector<bool>& blocked)
{
    if (m_preview)
        m_preview->setIsVisible(false);
    if (!m_footprint)
        m_footprint = createLines(m_root);
    m_footprint->setIsVisible(true);
    const auto& first = poses.empty() ? end : poses.front();
    const auto& last = poses.empty() ? end : poses.back();
    if (m_footprintId == def.id && m_blockedCells == blocked && first.yaw == m_first.yaw &&
        first.position.distance(m_first.position) < .0001f && last.position.distance(m_last.position) < .0001f)
        return;
    m_footprintId = def.id;
    m_blockedCells = blocked;
    m_first = first;
    m_last = last;
    m_footprint->clear();
    AABB box;
    includePieces(box, def, {});
    const vec3 invalid(1.f,.035f,.045f);
    if (poses.empty())
        appendBox(*m_footprint, box, end, invalid);
    for (size_t i = 0; i < poses.size(); ++i)
    {
        if (blocked[i])
        {
            appendBox(*m_footprint, box, poses[i], invalid);
            const vec3 low = box.min(), high = box.max();
            const auto& pose = poses[i];
            m_footprint->append(pose.transform({low.x,high.y,low.z}), pose.transform(high), invalid);
            m_footprint->append(pose.transform({low.x,high.y,high.z}), pose.transform({high.x,high.y,low.z}), invalid);
            continue;
        }
        const vec3 color = i == 0 ? vec3(1.f, .72f, .1f) :
                           i + 1 == poses.size() ? vec3(1.f) : vec3(.15f, .92f, .8f);
        appendBox(*m_footprint, box, poses[i], color, i > 0 && i + 1 < poses.size());
    }
    m_footprint->initBuffer();
}

void SceneryVisuals::updateGizmo(const SceneryGizmo* gizmo)
{
    if (gizmo && !m_gizmo)
        m_gizmo = createLines(m_root);
    if (m_gizmo)
        m_gizmo->setIsVisible(gizmo != nullptr);
    if (gizmo)
        gizmo->draw(*m_gizmo);
}

void SceneryVisuals::updateGrid(SceneryPose origin, float step)
{
    if (step <= 0)
    {
        if (m_grid)
            m_grid->setIsVisible(false);
        return;
    }
    if (!m_grid)
        m_grid = createLines(m_root);
    if (step != m_step)
    {
        m_step = step;
        m_grid->clear();
        const float extent = 5 * step;
        for (int i = -5; i <= 5; ++i)
        {
            const float v = i * step;
            const vec3 color = i ? vec3(.46f,.61f,.65f) : vec3(1,.77f,.25f);
            m_grid->append({v,0,-extent}, {v,0,extent}, color);
            m_grid->append({-extent,0,v}, {extent,0,v}, color);
        }
        m_grid->initBuffer();
    }
    m_grid->setIsVisible(true);
    applyPose(m_grid, origin);
}
}
