#include "CornellBoxEntry.h"
#include "3D/Primitive/CubePrimitive.h"
#include "3D/Primitive/SpherePrimitive.h"
#include "BackEnd/RenderBackEndBase.h"
#include "Base/Camera.h"
#include "Engine/Engine.h"
#include "Lighting/DirectionalLight.h"
#include "Lighting/PointLight.h"
#include "Rendering/GraphicsRenderer.h"
#include "Scene/SceneMgr.h"
#include "Technique/MaterialInstance.h"
#include "Texture/Texture.h"
#include "Utility/log/Log.h"

using namespace tzw;

namespace
{
void aim(vec3 eye, vec3 target)
{
    auto* camera = g_GetCurrScene()->defaultCamera();
    camera->setPos(eye);
    camera->lookAt(target, vec3(0, 1, 0));
}

void place(Drawable3D* object, vec3 position, vec3 reflectance, Texture* white, bool castShadow)
{
    auto* material = static_cast<MaterialInstance*>(object->getMaterial());
    material->setTex("DiffuseMap", white);
    material->setVar("TU_color", vec4(reflectance, 1));
    object->setCastShadow(castShadow);
    object->setIsAccpectOcTtree(true);
    object->setPos(position);
    g_GetCurrScene()->addNode(object);
}
}

void CornellBoxEntry::onStart()
{
    auto* scene = g_GetCurrScene();
    auto size = Engine::shared()->winSize();
    scene->defaultCamera()->setPerspective(36.5f, size.x / size.y, 0.05f, 45.f);
    aim({0, 3.15f, 9.6f}, {0, 1.92f, -1});
    unsigned char pixel[] = {255, 255, 255, 255};
    auto* white = new Texture(pixel, 1, 1, ImageFormat::RGBA8_UNorm);
    auto wall = [&](vec3 center, vec3 size)
    {
        place(new CubePrimitive(size.x, size.z, size.y), center, {0.77f, 0.77f, 0.77f}, white, false);
    };
    wall({0, -0.1f, 0}, {8.4f, 0.2f, 8});
    wall({0, 5.6f, 0}, {8.4f, 0.2f, 8});
    wall({0, 2.75f, -3.6f}, {8.4f, 5.5f, 0.2f});
    wall({-4.1f, 2.75f, 0}, {0.2f, 5.5f, 8});
    wall({4.1f, 2.75f, 0}, {0.2f, 5.5f, 8});
    auto sphere = [&](float x, float z, float radius, vec3 color)
    {
        place(new SpherePrimitive(radius, 92), {x, radius, z}, color, white, true);
    };
    sphere(-2.38f, -1.68f, 1.43f, {0.92f, 0.018f, 0.012f});
    sphere(2.56f, -1.72f, 1.24f, {0.018f, 0.10f, 0.96f});
    sphere(0.24f, -0.94f, 0.91f, {0.96f, 0.51f, 0.012f});
    sphere(-0.96f, 1.38f, 0.69f, {0.012f, 0.73f, 0.26f});
    sphere(1.45f, 1.74f, 0.54f, {0.89f, 0.021f, 0.34f});

    // Only the balls cast shadows. Use the same white key and fill in every capture.
    auto* sun = scene->getDirectionLight();
    sun->setDir(vec3(0.10f, -1, -0.32f).normalized());
    sun->setLightColor({1, 1, 1});
    sun->setIntensity(3.1f);
    auto* fill = new PointLight();
    fill->setPos({0, 5.1f, 0.6f});
    fill->setRadius(9.f);
    fill->setIntensity(1.35f);
    scene->addNode(fill);
    scene->getAmbient()->setIntensity(0.f);

    auto& settings = GraphicsRenderer::shared()->renderSettings();
    settings.setFogEnabled(false);
    settings.setBloomEnabled(false);
    settings.setSSREnabled(false);
    settings.setShadowsEnabled(true);
    auto& gi = settings.sdfgi();
    gi.hasFocus = true;
    gi.focus = vec3(0, 2.75f, 0);
    if (!m_captureDir.empty())
    {
        std::error_code error;
        std::filesystem::create_directories(m_captureDir, error);
        if (error)
        {
            tlogError("Cannot create capture directory %s: %s", m_captureDir.u8string().c_str(), error.message().c_str());
            m_captureDir.clear();
            return;
        }
        settings.setRenderThreadEnabled(false);
        settings.setGIEnabled(false);
    }
}

void CornellBoxEntry::onUpdate(float)
{
    if (m_captureDir.empty()) return;
    auto& settings = GraphicsRenderer::shared()->renderSettings();
    auto& gi = settings.sdfgi();
    auto capture = [&](const char* filename)
    {
        auto path = (m_captureDir / filename).u8string();
        if (!Engine::shared()->getRenderBackEnd()->requestScreenshot(path))
            tlogError("Cannot request screenshot %s", path.c_str());
    };
    ++m_frame;
    if (m_frame == 40) capture("01-direct.png");
    if (m_frame == 41)
    {
        settings.setGIEnabled(true);
        settings.setGIMethod(GIMethod::SSGI);
    }
    if (m_frame == 120) capture("02-ssgi.png");
    // Observe the backs of the balls too. All reconstruction still uses the normal GBuffer.
    if (m_frame == 121)
    {
        settings.setGIMethod(GIMethod::SDFGI);
        aim({0, 3.6f, -3.3f}, {0, 0.8f, 1.8f});
    }
    if (m_frame == 124) aim({-3.8f, 3.7f, 2.7f}, {1, 0.8f, -1});
    if (m_frame == 127) aim({3.8f, 3.7f, 2.7f}, {-1, 0.8f, -1});
    if (m_frame == 130) aim({0, 3.15f, 9.6f}, {0, 1.92f, -1});
    if (m_frame == 390) capture("03-sdfgi.png");
    if (m_frame == 391) gi.debugView = SDFGIDebugView::Indirect;
    if (m_frame == 415) capture("04-indirect.png");
    if (m_frame == 416) gi.debugView = SDFGIDebugView::Surface;
    if (m_frame == 418) capture("05-voxels.png");
    if (m_frame == 419)
    {
        gi.freeze = true;
        gi.debugView = SDFGIDebugView::VoxelCells;
        capture("06-cells.png");
    }
    if (m_frame == 420)
    {
        gi.freeze = false;
        gi.debugView = SDFGIDebugView::None;
    }
}
