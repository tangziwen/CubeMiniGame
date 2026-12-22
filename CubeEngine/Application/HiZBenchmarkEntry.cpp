#include "HiZBenchmarkEntry.h"

#include "3D/Primitive/CubePrimitive.h"
#include "BackEnd/RenderBackEndBase.h"
#include "Engine/Engine.h"
#include "Lighting/DirectionalLight.h"
#include "Rendering/GraphicsRenderer.h"
#include "Scene/SceneMgr.h"
#include "Texture/Texture.h"
#include "Utility/log/Log.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>

using namespace tzw;

namespace
{
constexpr int GRID = 32;
constexpr float SPACING = 4.f;
constexpr int VIEWS = 12;
constexpr int WARMUP = 6;
constexpr int SAMPLES = 6;
constexpr const char* HEIGHTS[] = {"low", "middle", "high"};

// Share the cube buffers, but submit one non-instanced draw for each visible box.
class BenchmarkBox final : public Drawable3D
{
public:
    explicit BenchmarkBox(CubePrimitive& cube) : m_mesh(cube.getMesh())
    {
        setCamera(cube.camera());
        setLocalAABB(cube.localAABB());
        setIsAccpectOcTtree(true);
    }
    Mesh* getMesh() override { return m_mesh; }

private:
    Mesh* m_mesh;
};
}

HiZBenchmarkEntry::HiZBenchmarkEntry(unsigned seed, const std::filesystem::path& captureDir)
    : m_seed(seed), m_random(seed), m_captureDir(captureDir)
{
}

float HiZBenchmarkEntry::randomRange(float low, float high)
{
    return low + (high - low) * (float(m_random() >> 8) / 16777216.f);
}

void HiZBenchmarkEntry::onStart()
{
    if (!m_captureDir.empty())
    {
        std::error_code error;
        std::filesystem::create_directories(m_captureDir, error);
        if (!error) m_csv.open(m_captureDir / ("hiz-" + std::to_string(m_seed) + ".csv"));
        if (error || !m_csv)
        {
            tlogError("Cannot write Hi-Z benchmark results in %s", m_captureDir.u8string().c_str());
            std::exit(EXIT_FAILURE);
        }
        m_csv << "seed,view,height,eye_x,eye_y,eye_z,target_x,target_y,target_z,gbuffer_off,gbuffer_on,"
                 "total_off,total_on,saved,saved_pct,png_equal\n";
    }
    auto& settings = GraphicsRenderer::shared()->renderSettings();
    settings.setRenderThreadEnabled(false);
    settings.setOcclusionCullingEnabled(false);
    settings.setShadowsEnabled(false);
    settings.setAAEnabled(false);
    settings.setSSREnabled(false);
    settings.setGIEnabled(false);
    settings.setBloomEnabled(false);
    settings.setFogEnabled(false);

    auto* scene = g_GetCurrScene();
    const auto size = Engine::shared()->winSize();
    scene->defaultCamera()->setPerspective(62.f, size.x / size.y, 0.1f, 350.f);
    scene->getDirectionLight()->setLightColor(vec3(1.f));
    scene->getDirectionLight()->setIntensity(4.f);
    unsigned char white[] = {255, 255, 255, 255};
    auto* texture = new Texture(white, 1, 1, ImageFormat::RGBA8_UNorm);
    const vec3 colors[] = {{0.26f, 0.32f, 0.38f}, {0.10f, 0.40f, 0.55f}, {0.90f, 0.36f, 0.16f},
                           {0.82f, 0.70f, 0.43f}, {0.25f, 0.64f, 0.58f}, {0.45f, 0.52f, 0.73f},
                           {0.70f, 0.79f, 0.83f}, {0.83f, 0.54f, 0.42f}};
    MaterialInstance* materials[std::size(colors)];
    for (size_t i = 0; i < std::size(colors); ++i)
    {
        materials[i] = MaterialInstance::createFromMaterial("ModelStd");
        materials[i]->setTex("DiffuseMap", texture);
        materials[i]->setVar("TU_color", vec4(colors[i], 1));
    }
    auto* floor = new CubePrimitive(1, 1, 1, false);
    floor->setMaterial(materials[0]);
    floor->setScale(GRID * SPACING + 60, 1, GRID * SPACING + 60);
    floor->setPos(0, -0.5f, 0);
    floor->setIsAccpectOcTtree(false);
    scene->addNode(floor);
    for (int z = 0; z < GRID; ++z)
    {
        for (int x = 0; x < GRID; ++x)
        {
            const float width = randomRange(1.f, 3.8f);
            const float depth = randomRange(1.f, 3.8f);
            const float h = randomRange(0.f, 1.f);
            const float height = 1 + 16 * h * h;
            // Jitter inside each cell to avoid intersecting geometry and coplanar walls.
            const float px = (x - GRID * 0.5f + 0.5f) * SPACING + randomRange(-0.48f, 0.48f) * (SPACING - width);
            const float pz = (z - GRID * 0.5f + 0.5f) * SPACING + randomRange(-0.48f, 0.48f) * (SPACING - depth);
            auto* box = new BenchmarkBox(*floor);
            box->setMaterial(materials[1 + m_random() % (std::size(colors) - 1)]);
            box->setScale(width, height, depth);
            box->setPos(px, height * 0.5f, pz);
            scene->addNode(box);
        }
    }
    tlog("Hi-Z seed=%u, %d boxes + floor, %dx%d, %d warmup + %d measured frames per setting",
         m_seed, GRID * GRID, int(size.x), int(size.y), WARMUP, SAMPLES);
    placeCamera();
}

void HiZBenchmarkEntry::placeCamera()
{
    const float angle = randomRange(0.f, 6.2831853f);
    const float x = std::cos(angle), z = std::sin(angle);
    const float radius = (GRID * SPACING * 0.5f + randomRange(8.f, 20.f)) / std::max(std::abs(x), std::abs(z));
    const int band = m_view % 3;
    const float height = band == 0 ? randomRange(2.f, 7.f) : band == 1 ? randomRange(15.f, 32.f) : randomRange(65.f, 110.f);
    m_eye = vec3(radius * x, height, radius * z);
    m_target = {randomRange(-18.f, 18.f), 4.f, randomRange(-18.f, 18.f)};
    auto* scene = g_GetCurrScene();
    scene->defaultCamera()->setPos(m_eye);
    scene->defaultCamera()->lookAt(m_target, vec3(0, 1, 0));
    scene->getDirectionLight()->setDir(vec3(-x, -1.2f, -z).normalized());
}

std::filesystem::path HiZBenchmarkEntry::capturePath(bool enabled) const
{
    return m_captureDir / ("hiz-" + std::to_string(m_seed) + "-" + std::to_string(m_view + 1) +
                           (enabled ? "-on.png" : "-off.png"));
}

void HiZBenchmarkEntry::reportView()
{
    const auto& off = m_counts[0];
    const auto& on = m_counts[1];
    const double saved = double(off.total) - double(on.total);
    const double percent = off.total ? 100.0 * saved / off.total : 0;
    m_sumOff += off.total;
    m_sumOn += on.total;
    tlog("Hi-Z view=%d %s GBuffer %zu -> %zu, total %zu -> %zu, saved %.0f (%.2f%%)",
         m_view + 1, HEIGHTS[m_view % 3], off.gBuffer, on.gBuffer, off.total, on.total, saved, percent);
    if (off.gBuffer <= 1 || off.gBuffer > GRID * GRID + 1 || on.gBuffer <= 1 ||
        off.total - off.gBuffer != on.total - on.gBuffer || saved < 0)
    {
        tlogError("Unexpected draw counts for Hi-Z view %d", m_view + 1);
        m_failed = true;
    }
    if (!m_captureDir.empty())
    {
        std::ifstream a(capturePath(false), std::ios::binary), b(capturePath(true), std::ios::binary);
        using Byte = std::istreambuf_iterator<char>;
        const bool equal = a && b && a.peek() != EOF && std::equal(Byte(a), Byte(), Byte(b), Byte());
        if (!equal)
        {
            tlogError("Missing or different Hi-Z capture pair for view %d", m_view + 1);
            m_failed = true;
        }
        m_csv << m_seed << ',' << m_view + 1 << ',' << HEIGHTS[m_view % 3] << ','
              << m_eye.x << ',' << m_eye.y << ',' << m_eye.z << ','
              << m_target.x << ',' << m_target.y << ',' << m_target.z << ','
              << off.gBuffer << ',' << on.gBuffer << ',' << off.total << ',' << on.total << ','
              << saved << ',' << percent << ',' << equal << std::endl;
        if (!m_csv) m_failed = true;
    }
}

void HiZBenchmarkEntry::onUpdate(float)
{
    // With inline rendering, onUpdate observes the completed submission from the previous tick.
    auto* renderer = GraphicsRenderer::shared();
    if (m_frame > WARMUP)
    {
        Counts current{renderer->lastFrameDrawCallCount("GBufferPass"), renderer->lastFrameDrawCallCount()};
        auto& measured = m_counts[m_enabled];
        if (m_frame > WARMUP + 1 && (current.total != measured.total || current.gBuffer != measured.gBuffer))
        {
            tlogError("Unstable Hi-Z draw counts at view %d, frame %d", m_view + 1, m_frame);
            m_failed = true;
        }
        measured = current;
    }
    if (m_frame == WARMUP + SAMPLES)
    {
        if (m_enabled)
        {
            reportView();
            if (++m_view == VIEWS)
            {
                if (m_csv.is_open())
                {
                    m_csv.close();
                    if (!m_csv) m_failed = true;
                }
                if (m_sumOn == m_sumOff)
                {
                    tlogError("No draws were culled in any of the dense box views");
                    m_failed = true;
                }
                tlog("Hi-Z %d views, mean total %.2f -> %.2f, saved %.2f%%, %s", VIEWS,
                     double(m_sumOff) / VIEWS, double(m_sumOn) / VIEWS,
                     m_sumOff ? 100.0 * (1.0 - double(m_sumOn) / m_sumOff) : 0.0, m_failed ? "FAILED" : "OK");
                std::exit(m_failed ? EXIT_FAILURE : EXIT_SUCCESS);
            }
            placeCamera();
        }
        m_enabled = !m_enabled;
        renderer->renderSettings().setOcclusionCullingEnabled(m_enabled);
        m_frame = 0;
    }
    if (++m_frame == WARMUP + SAMPLES && !m_captureDir.empty() &&
        !Engine::shared()->getRenderBackEnd()->requestScreenshot(capturePath(m_enabled).u8string()))
    {
        tlogError("Cannot queue Hi-Z screenshot for view %d", m_view + 1);
        m_failed = true;
    }
}
