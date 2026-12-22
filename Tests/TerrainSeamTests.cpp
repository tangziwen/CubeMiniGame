#include "3D/Terrain/TerrainMeshCache.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "3D/Terrain/TerrainMesher.h"
#include "3D/Terrain/TerrainNeighborResolver.h"
#include "3D/Terrain/TerrainSampler.h"
#include "Math/Ray.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>

namespace
{
using namespace tzw;
int failures = 0;

void expect(bool condition, const char* message)
{
    if (!condition)
    {
        ++failures;
        std::cerr << message << '\n';
    }
}

struct MapFixture
{
    std::filesystem::path directory;
    GameMap* map = nullptr;

    MapFixture()
    {
        GAME_MAP_WIDTH_VOXELS = GAME_MAP_HEIGHT_VOXELS = GAME_MAP_DEPTH_VOXELS = 64;
        map = GameMap::shared();
        directory = std::filesystem::temp_directory_path() / ("CubeTerrainSeamTests-"
            + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directory(directory);
    }

    ~MapFixture()
    {
        std::filesystem::remove(directory / "terrain.json");
        std::filesystem::remove(directory / "pages.bin");
        std::filesystem::remove(directory);
    }

    template<typename Density>
    void fill(Density density)
    {
        // Load a CPU-only snapshot: GameMap::init also initializes GPU vegetation.
        std::ofstream manifest(directory / "terrain.json");
        manifest << R"({"Version":2,"WidthVoxels":64,"HeightVoxels":64,"DepthVoxels":64,
            "BlockSize":1,"PageSize":64,"PageCount":1,"PageOrder":"LinearPageIdAscending"})";
        manifest.close();
        std::ofstream pages(directory / "pages.bin", std::ios::binary);
        auto writeUint = [&](uint32_t value)
        {
            pages.write(reinterpret_cast<const char*>(&value), sizeof(value));
        };
        pages.write("TZWTERR1", 8);
        writeUint(2);
        writeUint(64);
        writeUint(1);
        writeUint(0);
        writeUint(0);
        writeUint(0);
        const uint32_t count = 64 * 64 * 64;
        std::vector<unsigned char> bytes(count);
        for (int x = 0; x < 64; ++x)
        {
            for (int y = 0; y < 64; ++y)
            {
                for (int z = 0; z < 64; ++z)
                {
                    bytes[x * 64 * 64 + y * 64 + z] = density(x, y, z);
                }
            }
        }
        writeUint(count);
        pages.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        std::fill(bytes.begin(), bytes.end(), 1);
        writeUint(count);
        pages.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        bytes.assign(count * 4, 0);
        writeUint(count * 4);
        pages.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        pages.close();
        expect(map->unserializeTerrainSnapshot((directory / "terrain.json").string(),
            (directory / "pages.bin").string()), "Load synthetic terrain snapshot");
    }
};

void testTerrainTypes(MapFixture& fixture)
{
    GameMap* map = fixture.map;
    const std::string manifest = (fixture.directory / "terrain.json").string();
    const std::string pages = (fixture.directory / "pages.bin").string();
    // Start without any edited pages so every column must come from the selected generator.
    std::ofstream(manifest) << R"({"Version":2,"WidthVoxels":64,"HeightVoxels":64,"DepthVoxels":64,
        "BlockSize":1,"PageSize":64,"PageCount":0,"PageOrder":"LinearPageIdAscending",
        "MaxHeight":10,"MinHeight":3,"ProceduralSeed":2026})";
    if (!map->unserializeTerrainSnapshot(manifest, pages))
    {
        expect(false, "Initialize procedural terrain");
        return;
    }
    for (GameMap::MapType type : {GameMap::MapType::Plain, GameMap::MapType::Noise})
    {
        map->setMapType(type);
        const bool plain = type == GameMap::MapType::Plain;
        const float h = map->getHeight(vec2(0, 0));
        expect(map->serializeTerrainSnapshot(manifest, pages), "Save a procedural world without edits");
        map->setMapType(plain ? GameMap::MapType::Noise : GameMap::MapType::Plain);
        map->setMaxHeight(5);
        expect(map->unserializeTerrainSnapshot(manifest, pages), "Reload the current terrain format");
        expect(map->getMapType() == type && map->proceduralSeed() == 2026 && map->maxHeight() == 10
            && map->getHeight(vec2(0, 0)) == h, "Restore terrain generator and parameters");
        bool varied = false;
        for (int x : {5, 19, 32, 59})
        {
            const vec3 p = map->voxelToWorldPos(x, 0, 32);
            const float height = map->getHeight(p.xz());
            varied |= std::abs(height - h) > 0.001f;
            expect(!plain || height == 10.f, "Plain world uses the configured constant height");
            const int y = static_cast<int>(std::floor(height));
            expect(map->sampleVoxelDensity(x, y, 32) < 128 && map->sampleVoxelDensity(x, y + 1, 32) >= 128,
                "Generated voxel columns cross the selected surface");
            expect(map->sampleVoxelDensity(x, y, 32) == map->sampleProceduralVoxel(x, y, 32).w,
                "Cached and direct density samples agree");
        }
        expect(varied == !plain, "Only natural terrain varies across columns");
    }
}

void testSurfaceBrushes(MapFixture& fixture)
{
    fixture.fill([](int, int y, int) { return y <= 20 ? 0 : 255; });
    GameMap* map = fixture.map;
    TerrainEditSystem edits;
    edits.bind(map, nullptr, nullptr);
    const vec3 offset = map->getMapOffset();
    float boundaryHeight = 0;
    for (const vec3& p : {vec3(63, 20, 31.5f), vec3(12.5f, 20, 63), vec3(63, 20, 63)})
    {
        expect(edits.surfaceHeightNear(offset + p, 2.f, boundaryHeight) && boundaryHeight == offset.y + 20.5f,
            "Height at the last column does not require a sample outside the map");
    }
    expect(!edits.surfaceHeightNear(offset + vec3(63.5f, 20, 32), 2.f, boundaryHeight),
        "Do not extend the surface beyond the last column");
    map->writeVoxelDensity(11, 20, 10, 255);
    map->writeVoxelDensity(11, 19, 10, 255);
    map->writeVoxelDensity(11, 18, 10, 255);
    expect(edits.surfaceHeightNear(offset + vec3(10, 20.5f, 10), 0.5f, boundaryHeight)
        && !edits.surfaceHeightNear(offset + vec3(10.5f, 20.5f, 10), 0.5f, boundaryHeight),
        "Skip zero-weight neighbors without bridging gaps");
    TerrainSurfaceBrush brush;
    brush.centerWorld = offset + vec3(32.f, 20.5f, 32.f);
    brush.radius = 3.f;
    brush.strength = 1.f;
    auto height = [&](int x)
    {
        float h = 0.f;
        expect(edits.surfaceHeightNear(offset + vec3(static_cast<float>(x), 20.5f, 32), 12.f, h), "Find the edited surface");
        return h - offset.y;
    };

    brush.tool = TerrainSurfaceTool::Paint;
    brush.materialIndex = TerrainMaterialCount;
    expect(!edits.applySurfaceBrush(brush).changed, "Reject an out-of-atlas material");
    brush.materialIndex = 8;
    expect(edits.applySurfaceBrush(brush).changed, "Paint the surface");
    expect(!edits.applySurfaceBrush(brush).changed, "Repeated paint leaves the revision unchanged");
    expect(map->paintedMaterial(32, 12, 32) == -1, "Surface paint leaves the deep volume alone");
    brush.tool = TerrainSurfaceTool::Raise;
    edits.applySurfaceBrush(brush);
    expect(std::abs(height(32) - 21.5f) < 0.02f, "Raise the center by a voxel");
    expect(std::abs(height(36) - 20.5f) < 0.02f, "Preserve ground outside the footprint");
    brush.tool = TerrainSurfaceTool::Lower;
    edits.applySurfaceBrush(brush);
    expect(std::abs(height(32) - 20.5f) < 0.02f, "Lower the center again");
    brush.tool = TerrainSurfaceTool::Flatten;
    brush.targetHeight = offset.y + 25.25f;
    edits.applySurfaceBrush(brush);
    expect(std::abs(height(32) - 25.25f) < 0.02f, "Flatten upward to a sampled fractional height");
    expect(map->paintedMaterial(32, 25, 32) == 8, "Move surface paint onto the raised plateau");
    brush.tool = TerrainSurfaceTool::Smooth;
    brush.centerWorld.y = offset.y + 25.25f;
    edits.applySurfaceBrush(brush);
    expect(height(32) < 25.f && height(32) > 20.5f, "Smooth the local peak toward its neighbors");
    brush.tool = TerrainSurfaceTool::Flatten;
    brush.targetHeight = offset.y + 18.25f;
    edits.applySurfaceBrush(brush);
    expect(std::abs(height(32) - 18.25f) < 0.02f, "Cut back down to the locked plane");
    const auto manifest = (fixture.directory / "terrain.json").string();
    const auto pages = (fixture.directory / "pages.bin").string();
    expect(map->serializeTerrainSnapshot(manifest, pages), "Save the reshaped and painted terrain");
    expect(map->unserializeTerrainSnapshot(manifest, pages), "Reload the new terrain format");
    edits.deformSphere(offset + vec3(32, 18, 32), 1.5f, 0.1f);
    expect(map->sampleVoxel(32, 18, 32).matInfo.matIndex1 == 8, "Keep hand paint after reload and volume edits");
    expect(!edits.deformBox(brush.centerWorld, vec3(1), 0).changed, "A zero-strength stamp leaves the map clean");
}

struct SeamFixture
{
    TerrainOctree octree;
    TerrainMeshCache cache;
    TerrainSampler sampler;
    TerrainNodeKey fineKey;
    TerrainNodeKey coarseKey;

    SeamFixture(GameMap* map, int face)
        : octree(TerrainOctreeConfig::fromVoxelDomain(64, 64, 64, 16, 1, map->getMapOffset()))
        , sampler(vec3i(64, 64, 64))
    {
        int fine[3] = { 2, 2, 2 };
        int coarse[3] = { 1, 1, 1 };
        fine[face / 2] = face % 2 == 0 ? 2 : 1;
        coarse[face / 2] = face % 2 == 0 ? 0 : 1;
        fineKey = TerrainNodeKey(2, fine[0], fine[1], fine[2]);
        coarseKey = TerrainNodeKey(1, coarse[0], coarse[1], coarse[2]);
        resetCut();
    }

    void resetCut()
    {
        octree.renderSet().clear();
        octree.renderSet().addNode(octree.ensureNode(fineKey));
        octree.renderSet().addNode(octree.ensureNode(coarseKey));
    }
};

using PointKey = std::array<int, 3>;
using TriangleKey = std::array<PointKey, 3>;
using EdgeKey = std::array<PointKey, 2>;

bool hitsGround(const Mesh& mesh, const vec3& origin)
{
    const Ray ray(origin, vec3(0, -1, 0));
    for (size_t i = 0; i < mesh.m_indices.size(); i += 3)
    {
        const vec3& a = mesh.m_vertices[mesh.m_indices[i]].m_pos;
        const vec3& b = mesh.m_vertices[mesh.m_indices[i+1]].m_pos;
        const vec3& c = mesh.m_vertices[mesh.m_indices[i+2]].m_pos;
        if (vec3::CrossProduct(b-a, c-a).y > 0 && ray.intersectTriangle(a, b, c))
        {
            return true;
        }
    }
    return false;
}

void addMeshTriangles(const Mesh& mesh, const vec3& offset, std::set<TriangleKey>& triangles)
{
    for (size_t i = 0; i < mesh.m_indices.size(); i += 3)
    {
        TriangleKey triangle;
        for (int j = 0; j < 3; ++j)
        {
            const vec3 p = mesh.m_vertices[mesh.m_indices[i + j]].m_pos - offset;
            triangle[j] = { static_cast<int>(std::lround(p.x * 10000)),
                static_cast<int>(std::lround(p.y * 10000)), static_cast<int>(std::lround(p.z * 10000)) };
        }
        std::sort(triangle.begin(), triangle.end());
        triangles.insert(triangle);
    }
}

int countOpenSeamEdges(const std::set<TriangleKey>& triangles, int axis)
{
    std::map<EdgeKey, int> edges;
    for (const auto& triangle : triangles)
    {
        for (int i = 0; i < 3; ++i)
        {
            EdgeKey edge = { triangle[i], triangle[(i + 1) % 3] };
            std::sort(edge.begin(), edge.end());
            ++edges[edge];
        }
    }
    int openCount = 0;
    for (const auto& pair : edges)
    {
        if (pair.second != 1)
        {
            continue;
        }
        bool nearSeam = true;
        for (const auto& point : pair.first)
        {
            nearSeam &= std::abs(point[axis] - 320000) < 18000;
            nearSeam &= std::abs(point[(axis + 1) % 3] - 400000) < 40000;
            nearSeam &= std::abs(point[(axis + 2) % 3] - 400000) < 40000;
        }
        openCount += nearSeam ? 1 : 0;
    }
    return openCount;
}

int countOpenSeamEdges(SeamFixture& fixture, int axis)
{
    TerrainMesher mesher;
    const TerrainRenderSet& cut = fixture.octree.renderSet();
    std::set<TriangleKey> triangles;
    for (TerrainOctreeNode* node : cut.nodes())
    {
        const TerrainMeshSeamSet seams = makeTerrainMeshSeams(fixture.octree, cut, *node);
        const TerrainMeshRequest request = makeTerrainMeshRequest(*node, fixture.octree.config(), 1, seams);
        TerrainSampleBuffer buffer;
        expect(fixture.sampler.sample(request, buffer), "Sample seam mesh");
        TerrainMeshBuildResult result = mesher.build(request, buffer);
        expect(result.state == TerrainMeshState::Ready, "Build CPU seam mesh");
        if (result.mesh)
            addMeshTriangles(*result.mesh, fixture.octree.config().mapOffset, triangles);
    }
    return countOpenSeamEdges(triangles, axis);
}

void testStreamingSeams(MapFixture& fixture)
{
    fixture.fill([](int, int y, int) { return y <= 40 ? 0 : 255; });
    const TerrainOctreeConfig config = TerrainOctreeConfig::fromVoxelDomain(64,64,64,16,1,fixture.map->getMapOffset());
    TerrainOctree octree(config);
    TerrainMeshCache cache;
    TerrainSampler sampler(config.domainSize);
    TerrainMesher mesher;
    TerrainRenderSet active;
    TerrainRenderSet& target = octree.renderSet();
    TerrainOctreeNode* left = octree.ensureNode(TerrainNodeKey(1,0,1,1));
    TerrainOctreeNode* right = octree.ensureNode(TerrainNodeKey(1,1,1,1));
    TerrainOctreeNode* front = octree.ensureNode(TerrainNodeKey(1,1,1,0));
    TerrainOctreeNode* diagonal = octree.ensureNode(TerrainNodeKey(1,0,1,0));
    target.addNode(left);
    target.addNode(right);
    target.addNode(front);
    target.addNode(diagonal);
    const TerrainRenderSet coarse = target;
    auto build = [&](TerrainOctreeNode* node)
    {
        TerrainMeshRequest request = cache.makeRequest(*node, config, makeTerrainMeshSeams(octree, target, *node));
        TerrainSampleBuffer buffer;
        expect(sampler.sample(request, buffer), "Sample streaming mesh");
        cache.markRequested(request);
        expect(cache.storePending(request, mesher.build(request, buffer).mesh), "Stage streaming mesh");
        node->setDirty(false);
    };
    auto publish = [&]
    {
        std::vector<TerrainMeshSeamSet> seams;
        for (TerrainOctreeNode* node : target.nodes())
        {
            seams.push_back(makeTerrainMeshSeams(octree, target, *node));
        }
        cache.publishReadyMeshes(target, seams, active);
        std::set<TriangleKey> triangles;
        for (TerrainOctreeNode* node : active.nodes())
            addMeshTriangles(*cache.find(node->key())->mesh, config.mapOffset, triangles);
        const int open = countOpenSeamEdges(triangles, 0);
        if (open) std::cerr << "Streaming seam has " << open << " open edges\n";
        expect(open == 0, "Every displayed frame must close the seam");
        bool flatNormals = true;
        int seamVertices = 0;
        for (TerrainOctreeNode* node : active.nodes())
        {
            const Mesh& mesh = *cache.find(node->key())->mesh;
            for (short_u index : mesh.m_indices)
            {
                const VertexData& vertex = mesh.m_vertices[index];
                const vec3 p = vertex.m_pos - config.mapOffset;
                if (std::abs(p.x - 32) < 2 && p.z > 28 && p.z < 61)
                {
                    ++seamVertices;
                    flatNormals &= (vertex.m_normal - vec3(0, 1, 0)).squaredLength() < 1e-8f;
                }
            }
        }
        expect(seamVertices > 0 && flatNormals, "The flat seam must stay lit uniformly during LOD handoffs");
        for (float z = 29.125f; z < 61; z += 1.0f)
        {
            for (float x = 30.25f; x < 34; x += 0.5f)
            {
                const vec3 origin = config.mapOffset + vec3(x, 64, z);
                expect(std::any_of(active.nodes().begin(), active.nodes().end(), [&](TerrainOctreeNode* node)
                {
                    return hitsGround(*cache.find(node->key())->mesh, origin);
                }), "A top-down ray must hit front-facing ground throughout the handoff");
            }
        }
        cache.releaseRetiredMeshes();
    };
    for (TerrainOctreeNode* node : coarse.nodes())
    {
        build(node);
    }
    publish();
    expect(octree.refineRenderNode(right->key(), TerrainLodContext()), "Refine the right branch");
    build(left);
    publish();
    build(front);
    for (int i = 0; i < 8; ++i)
    {
        build(right->child(i));
        publish();
    }
    expect(active.contains(right->key()), "Wait for the last diagonal seam in an L-shaped junction");
    build(diagonal);
    publish();
    expect(active.size() == 11, "Publish the refined branch with its rebuilt neighbors");

    target = coarse;
    build(right);
    publish();
    build(front);
    build(diagonal);
    publish();
    build(left);
    publish();
    expect(active.size() == coarse.size(), "Publish the coarser branch with its rebuilt neighbors");
}

void testCurvedSeams(MapFixture& mapFixture)
{
    for (int face = 0; face < 6; ++face)
    {
        const int axis = face / 2;
        const int tangent = (axis + 1) % 3;
        const float center = 31.0f;
        mapFixture.fill([&](int x, int y, int z)
        {
            const float p[3] = { static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) };
            const float a = p[axis] - center;
            const float b = p[tangent] - 37.7f;
            return static_cast<unsigned char>(std::clamp(std::lround(127.5f + 64 * (a * a + b * b - 6.25f)), 0l, 255l));
        });
        SeamFixture fixture(mapFixture.map, face);
        const int before = countOpenSeamEdges(fixture, axis);
        TerrainLodContext context;
        const int refined = fixture.octree.lodSelector().updateCompatibleRenderSet(
            fixture.octree, fixture.cache, fixture.sampler, mapFixture.map, context);
        if (refined > 0)
        {
            expect(!fixture.octree.renderSet().contains(fixture.coarseKey), "Refined coarse parent must leave the render cut");
        }
        const int after = countOpenSeamEdges(fixture, axis);
        expect(after == 0, "Refined curved seam must have no open edges");
        fixture.resetCut();
        expect(fixture.octree.lodSelector().updateCompatibleRenderSet(fixture.octree, fixture.cache,
            fixture.sampler, mapFixture.map, context) == refined, "Cached compatibility must survive distance-based reselection");
        std::cout << "Face " << face << ": open seam edges " << before << " -> " << after << '\n';
    }
}

void testCompatiblePlane(MapFixture& mapFixture)
{
    mapFixture.fill([](int x, int y, int z)
    {
        return static_cast<unsigned char>(std::clamp(64 + 64 * (y - 40), 0, 255));
    });
    for (int face = 0; face < 6; ++face)
    {
        SeamFixture fixture(mapFixture.map, face);
        TerrainLodContext context;
        expect(fixture.octree.lodSelector().updateCompatibleRenderSet(fixture.octree, fixture.cache,
            fixture.sampler, mapFixture.map, context) == 0, "Compatible planes must retain their 2:1 LOD cut");
    }
}

void testZeroGradient(MapFixture& fixture)
{
    // Two opposite solid corners give a Surface Nets vertex at a stationary point.
    fixture.fill([](int x, int y, int z)
    {
        return x == y && y == z && (x == 40 || x == 41) ? 0 : 255;
    });
    SeamFixture seam(fixture.map, 0);
    const TerrainOctreeConfig& config = seam.octree.config();
    const TerrainMeshRequest request = makeTerrainMeshRequest(*seam.octree.ensureNode(seam.fineKey), config, 1, {});
    TerrainSampleBuffer buffer;
    expect(seam.sampler.sample(request, buffer), "Sample a cell with opposing crossings");
    TerrainMeshBuildResult result = TerrainMesher().build(request, buffer);
    const std::vector<VertexData>& vertices = result.mesh->m_vertices;
    const vec3 center = config.mapOffset + vec3(40.5f);
    auto it = std::find_if(vertices.begin(), vertices.end(), [&](const VertexData& vertex)
    {
        return (vertex.m_pos - center).squaredLength() < 1e-8f;
    });
    expect(it != vertices.end() && (it->m_normal - vec3(1, 0, 0)).squaredLength() < 1e-8f,
        "A zero gradient falls back to the first outward crossing");
}

void testEditRechecksCompatibility(MapFixture& mapFixture)
{
    mapFixture.fill([](int, int, int) { return static_cast<unsigned char>(255); });
    SeamFixture fixture(mapFixture.map, 0);
    TerrainLodContext context;
    auto update = [&]()
    {
        return fixture.octree.lodSelector().updateCompatibleRenderSet(fixture.octree,
            fixture.cache, fixture.sampler, mapFixture.map, context);
    };
    expect(update() == 0, "Empty seam is compatible before editing");
    TerrainEditBounds edit;
    edit.voxelMin = vec3i(31, 40, 40);
    edit.voxelMaxExclusive = vec3i(32, 41, 41);
    auto write = [&](unsigned char density)
    {
        expect(mapFixture.map->writeVoxelDensity(31, 40, 40, density), "Edit seam fixture density");
        fixture.octree.markDirtyInBounds(edit);
        fixture.cache.invalidateInBounds(edit, fixture.octree.config());
    };
    auto changed = [&] { return fixture.cache.stitchRequirementsChanged(fixture.octree,
        fixture.sampler, mapFixture.map, 0.f); };
    auto cachedPair = [&] {
        return fixture.cache.find(fixture.fineKey)->stitchCompatibility.count(fixture.coarseKey) != 0;
    };
    TerrainEditBounds interior{vec3i(39,39,39), vec3i(40,40,40)};
    fixture.cache.invalidateInBounds(interior, fixture.octree.config());
    expect(cachedPair() && !changed(), "An interior edit preserves the cached boundary check");
    fixture.cache.invalidateInBounds(edit, fixture.octree.config(), false);
    expect(cachedPair() && !changed(), "Painting a seam preserves its cached density classification");
    fixture.cache.invalidateInBounds(edit, fixture.octree.config());
    expect(!changed(), "An unchanged boundary classification keeps the target LOD");
    write(0);
    expect(changed(), "A newly incompatible boundary changes the target");
    expect(update() > 0, "An edit must invalidate the cached compatible classification");
    write(255);
    expect(changed(), "A repaired boundary releases its forced refinement");
    fixture.resetCut();
    expect(update() == 0, "Removing an edit must allow the original coarse LOD again");
}

void testEditFootprint()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(1024, 1024, 1024, 16, 1, vec3(0, 0, 0));
    for (int power = 0; power < 4; ++power)
    {
        TerrainOctree octree(config);
        TerrainMeshCache cache;
        const int stride = 1 << power;
        for (int axis = 0; axis < 3; ++axis)
        {
            for (int side : { -1, 1 })
            {
                int f[3] = {2,2,2}, c[3] = {1,1,1};
                f[axis] = side < 0 ? 2 : 3;
                c[axis] = side < 0 ? 0 : 2;
                const TerrainNodeKey key(config.maxDepth - power, f[0], f[1], f[2]);
                const TerrainNodeKey neighbor(key.level - 1, c[0], c[1], c[2]);
                auto* node = octree.ensureNode(key);
                const int origin = f[axis] * 16 * stride;
                const int end = origin + 16 * stride;
                for (int outside = 0; outside <= 1; ++outside)
                {
                    int p[3] = {36 * stride, 36 * stride, 36 * stride};
                    p[axis] = side < 0 ? origin - 2 * stride - outside : end + 2 * stride + outside;
                    TerrainEditBounds edit;
                    edit.voxelMin = vec3i(p[0], p[1], p[2]);
                    edit.voxelMaxExclusive = edit.voxelMin + vec3i(1, 1, 1);
                    for (auto state : { TerrainMeshState::Ready, TerrainMeshState::Empty })
                    {
                        auto& entry = cache.ensure(key);
                        entry.state = state;
                        entry.stitchCompatibility[neighbor] = {};
                        node->setDirty(false);
                        octree.markDirtyInBounds(edit);
                        cache.invalidateInBounds(edit, config);
                        expect(node->isDirty() == (outside == 0), "Dirty footprint must include coarse endpoints only");
                        expect((entry.stitchCompatibility.count(neighbor) == 0) == (outside == 0), "Edits must invalidate seam checks, even without a cached mesh");
                        if (!outside)
                        {
                            expect(entry.state == TerrainMeshState::Empty, "Coarse-corner edits must invalidate mesh data");
                        }
                    }
                }
            }
        }
    }
}

void testMixedCut(MapFixture& fixture)
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(64, 64, 64, 16, 1, fixture.map->getMapOffset());
    // Axis planes exercise duplicate ownership; oblique planes cross seam edges/corners.
    const std::array<int, 4> planes[] = { {1,0,0,0}, {0,1,0,0}, {0,0,1,0},
        {-2,1,1,0}, {-2,1,1,1}, {-2,1,1,6}, {-1,2,1,3} };
    for (const auto& plane : planes)
    {
        const vec3 expectedNormal = vec3(static_cast<float>(plane[0]), static_cast<float>(plane[1]),
            static_cast<float>(plane[2])).normalized();
        fixture.fill([&](int x, int y, int z)
        {
            return static_cast<unsigned char>(std::clamp(std::lround(127.5 + 16 *
                (plane[0] * (x - 32) + plane[1] * (y - 32) + plane[2] * (z - 32) + plane[3])), 0l, 255l));
        });
        for (int refinedChild = 0; refinedChild < 8; ++refinedChild)
        {
            TerrainOctree octree(config);
            TerrainSampler sampler(vec3i(64, 64, 64));
            TerrainMesher mesher;
            for (int i = 0; i < 8; ++i)
            {
                const TerrainNodeKey key = TerrainNodeKey().child(i);
                if (i == refinedChild)
                {
                    for (int j = 0; j < 8; ++j)
                    {
                        octree.renderSet().addNode(octree.ensureNode(key.child(j)));
                    }
                }
                else
                {
                    octree.renderSet().addNode(octree.ensureNode(key));
                }
            }
            std::map<TriangleKey, int> triangles;
            std::map<EdgeKey, int> edges;
            std::map<EdgeKey, int> orientations;
            int degenerate = 0, wrongWinding = 0, wrongNormals = 0;
            auto interior = [](const PointKey& p)
            {
                return p[0] > 20000 && p[0] < 620000 && p[1] > 20000 && p[1] < 620000
                    && p[2] > 20000 && p[2] < 620000;
            };
            for (TerrainOctreeNode* node : octree.renderSet().nodes())
            {
                const auto seams = makeTerrainMeshSeams(octree, octree.renderSet(), *node);
                const auto request = makeTerrainMeshRequest(*node, config, 1, seams);
                TerrainSampleBuffer buffer;
                expect(sampler.sample(request, buffer), "Sample mixed LOD cut");
                auto result = mesher.build(request, buffer);
                expect(result.mesh != nullptr, "Build mixed LOD cut");
                if (!result.mesh)
                {
                    continue;
                }
                const Mesh& mesh = *result.mesh;
                for (size_t i = 0; i < mesh.m_indices.size(); i += 3)
                {
                    TriangleKey triangle;
                    vec3 positions[3];
                    for (int j = 0; j < 3; ++j)
                    {
                        const VertexData& vertex = mesh.m_vertices[mesh.m_indices[i+j]];
                        positions[j] = vertex.m_pos - config.mapOffset;
                        const vec3& p = positions[j];
                        triangle[j] = {static_cast<int>(std::lround(p.x * 10000)),
                            static_cast<int>(std::lround(p.y * 10000)), static_cast<int>(std::lround(p.z * 10000))};
                        if (interior(triangle[j]) && (vertex.m_normal - expectedNormal).squaredLength() > 0.001f)
                        {
                            ++wrongNormals;
                        }
                    }
                    if (interior(triangle[0]) && interior(triangle[1]) && interior(triangle[2]))
                    {
                        const vec3 normal = vec3::CrossProduct(positions[1] - positions[0], positions[2] - positions[0]);
                        degenerate += normal.squaredLength() <= 1e-18f;
                        if (vec3::DotProduct(normal, vec3(static_cast<float>(plane[0]), static_cast<float>(plane[1]), static_cast<float>(plane[2]))) < 0)
                        {
                            ++wrongWinding;
                            std::cerr << "Flipped triangle";
                            for (const auto& p : positions)
                            {
                                std::cerr << " (" << p.x << ',' << p.y << ',' << p.z << ')';
                            }
                            std::cerr << '\n';
                        }
                    }
                    for (int j = 0; j < 3; ++j)
                    {
                        EdgeKey edge = {triangle[j], triangle[(j+1)%3]};
                        const int orientation = edge[0] < edge[1] ? 1 : -1;
                        std::sort(edge.begin(), edge.end());
                        ++edges[edge];
                        orientations[edge] += orientation;
                    }
                    std::sort(triangle.begin(), triangle.end());
                    ++triangles[triangle];
                }
            }
            expect(wrongNormals == 0, "Inclined and axis-aligned plane normals must point toward air");
            int duplicates = 0, open = 0, nonmanifold = 0, inconsistent = 0;
            for (const auto& pair : triangles)
            {
                duplicates += pair.second > 1;
            }
            for (const auto& pair : edges)
            {
                if (!interior(pair.first[0]) || !interior(pair.first[1]))
                {
                    continue;
                }
                open += pair.second == 1;
                nonmanifold += pair.second > 2;
                inconsistent += pair.second == 2 && orientations[pair.first] != 0;
            }
            if (duplicates || open || nonmanifold || degenerate || wrongWinding || inconsistent)
            {
                std::cerr << "Mixed cut " << refinedChild << " plane " << plane[0] << ',' << plane[1]
                    << ',' << plane[2] << ',' << plane[3] << ": duplicate=" << duplicates << " open=" << open
                    << " nonmanifold=" << nonmanifold << " degenerate=" << degenerate
                    << " winding=" << wrongWinding << " orientation=" << inconsistent << '\n';
            }
            expect(duplicates == 0 && open == 0 && nonmanifold == 0 && degenerate == 0
                && wrongWinding == 0 && inconsistent == 0, "Mixed cut must have unique, consistently oriented manifold faces");
        }
    }
}

void checkClosedCuts(MapFixture& fixture, int size, const std::vector<int>& masks)
{
    for (int refinedMask : masks)
    {
        const TerrainOctreeConfig config = TerrainOctreeConfig::fromVoxelDomain(size,size,size,size/4,1,fixture.map->getMapOffset());
        TerrainOctree octree(config);
        TerrainMeshCache cache;
        TerrainSampler sampler(config.domainSize);
        TerrainMesher mesher;
        for (int i = 0; i < 8; ++i)
        {
            const auto key = TerrainNodeKey().child(i);
            if (refinedMask & (1 << i))
            {
                for (int j = 0; j < 8; ++j)
                {
                    octree.renderSet().addNode(octree.ensureNode(key.child(j)));
                }
            }
            else
            {
                octree.renderSet().addNode(octree.ensureNode(key));
            }
        }
        TerrainLodContext context;
        octree.lodSelector().updateCompatibleRenderSet(octree,cache,sampler,fixture.map,context);
        std::map<EdgeKey,int> edges;
        std::map<EdgeKey,int> orientation;
        std::map<PointKey, vec3> normals;
        bool consistentNormals = true;
        std::set<TriangleKey> triangles;
        std::vector<vec3> uncovered;
        const float center = size * 0.5f;
        for (float x = -1.875f; x < 2; x += 0.5f)
        {
            for (float z = -1.75f; z < 2; z += 0.5f)
            {
                uncovered.push_back(config.mapOffset + vec3(center+x, static_cast<float>(size), center+z));
            }
        }
        for (auto* node : octree.renderSet().nodes())
        {
            const auto request = makeTerrainMeshRequest(*node,config,1,
                makeTerrainMeshSeams(octree,octree.renderSet(),*node));
            TerrainSampleBuffer buffer;
            expect(sampler.sample(request,buffer), "Sample curved cut");
            auto result = mesher.build(request,buffer);
            const Mesh& mesh = *result.mesh;
            uncovered.erase(std::remove_if(uncovered.begin(), uncovered.end(), [&](const vec3& origin)
            {
                return hitsGround(mesh, origin);
            }), uncovered.end());
            for (size_t i=0;i<mesh.m_indices.size();i+=3)
            {
                TriangleKey triangle;
                for (int j=0;j<3;++j)
                {
                    const VertexData& vertex = mesh.m_vertices[mesh.m_indices[i+j]];
                    const vec3 p = vertex.m_pos - config.mapOffset;
                    triangle[j]={static_cast<int>(std::lround(p.x*10000)),
                        static_cast<int>(std::lround(p.y*10000)),static_cast<int>(std::lround(p.z*10000))};
                    const vec3& normal = normals.emplace(triangle[j], vertex.m_normal).first->second;
                    consistentNormals &= std::abs(normal.squaredLength() - 1.f) < 0.001f
                        && (normal - vertex.m_normal).squaredLength() < 1e-8f;
                }
                for (int j=0;j<3;++j)
                {
                    EdgeKey edge={triangle[j],triangle[(j+1)%3]};
                    const int direction = edge[0] < edge[1] ? 1 : -1;
                    std::sort(edge.begin(),edge.end());
                    ++edges[edge];
                    orientation[edge] += direction;
                }
                std::sort(triangle.begin(),triangle.end());
                expect(triangles.insert(triangle).second,"Curved cut must not emit duplicate triangles");
            }
        }
        expect(!triangles.empty(),"Curved cut must contain a surface");
        expect(consistentNormals, "Shared vertices on a curved cut need identical unit normals");
        expect(uncovered.empty(), "No top-down holes at a mixed LOD junction");
        int invalid=0;
        for (const auto& pair : edges)
        {
            invalid += pair.second != 2 || orientation[pair.first] != 0;
        }
        if (invalid)
        {
            std::cerr << "Refinement mask " << refinedMask << " invalid edges: " << invalid << '\n';
        }
        expect(invalid==0,"Entire closed curved cut must be watertight and manifold");
    }
}

void testClosedCurvedCut(MapFixture& fixture)
{
    fixture.fill([](int x, int y, int z)
    {
        const double dx = x - 31.3, dy = y - 30.7, dz = z - 31.8;
        return static_cast<unsigned char>(std::clamp(std::lround(127.5 + 32 *
            (std::sqrt(dx*dx + dy*dy + dz*dz) - 10.0)), 0l, 255l));
    });
    checkClosedCuts(fixture, 64, {1,2,4,8,16,32,64,128});

    // A ledge crosses the coarse edge (8,8,8)..(8,8,10) twice. Both adjacent
    // coarse cells still have vertices, so vertex existence alone is insufficient.
    fixture.fill([](int x, int y, int z)
    {
        const bool ledge = x == 8 && y == 8 && z == 9;
        const bool slope = x >= 3 && x <= 13 && z >= 3 && z <= 13 && y >= 3 && 2*y <= 15 + x - 8;
        return ledge || slope ? 0 : 255;
    });
    std::vector<int> masks;
    for (int mask = 0; mask < 256; ++mask)
    {
        masks.push_back(mask);
    }
    checkClosedCuts(fixture, 16, masks);
}

void testDiagonalCompatibility(MapFixture& fixture)
{
    fixture.fill([](int,int,int){return static_cast<unsigned char>(255);});
    const auto config=TerrainOctreeConfig::fromVoxelDomain(64,64,64,16,1,fixture.map->getMapOffset());
    for (int contactAxes : {2,3})
    {
        TerrainOctree octree(config);
        TerrainMeshCache cache;
        TerrainSampler sampler(vec3i(64,64,64));
        const TerrainNodeKey fineKey(2,2,2,2);
        const TerrainNodeKey coarseKey(1,0,0,contactAxes==3?0:1);
        auto reset=[&]()
        {
            octree.renderSet().clear();
            octree.renderSet().addNode(octree.ensureNode(fineKey));
            octree.renderSet().addNode(octree.ensureNode(coarseKey));
        };
        reset();
        TerrainLodContext context;
        expect(octree.lodSelector().updateCompatibleRenderSet(octree,cache,sampler,fixture.map,context)==0,
            "Empty diagonal contact is compatible");
        const vec3i point(31,31,contactAxes==3?31:40);
        expect(fixture.map->writeVoxelDensity(point.x,point.y,point.z,0),"Write diagonal fine-only feature");
        TerrainEditBounds edit;
        edit.voxelMin=point;
        edit.voxelMaxExclusive=point+vec3i(1,1,1);
        cache.invalidateInBounds(edit,config);
        expect(octree.lodSelector().updateCompatibleRenderSet(octree,cache,sampler,fixture.map,context)>0,
            "A missing coarse dual vertex at an edge/corner must refine its owner");
        expect(!octree.renderSet().contains(coarseKey),"Unsafe diagonal coarse neighbor must leave the cut");
        fixture.map->writeVoxelDensity(point.x,point.y,point.z,255);
        cache.invalidateInBounds(edit,config);
        reset();
        expect(octree.lodSelector().updateCompatibleRenderSet(octree,cache,sampler,fixture.map,context)==0,
            "Removing the diagonal edit must permit coarse LOD again");
    }
}

void testTerrainNeighborLookup()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(256, 80, 192, 16, 1, vec3());
    TerrainOctree octree(config);
    TerrainLodContext context;
    context.maxViewDistance = 100;
    for (int step = 0; step < 6; ++step)
    {
        context.viewerPosition = vec3(10 + 44 * step, 38, 90);
        context.keepDistantTerrain = step % 2 == 0;
        octree.update(context);
        const TerrainRenderSet& cut = octree.renderSet();
        for (TerrainOctreeNode* node : cut.nodes())
        {
            const auto seams = makeTerrainMeshSeams(octree, cut, *node);
            const vec3i low = node->region().voxelMin;
            const vec3i high = node->region().cellMaxExclusive();
            std::vector<TerrainNodeKey> expected;
            for (TerrainOctreeNode* other : cut.nodes())
            {
                const vec3i min = other->region().voxelMin;
                const vec3i max = other->region().cellMaxExclusive();
                if (node == other || max.x < low.x || min.x > high.x ||
                    max.y < low.y || min.y > high.y || max.z < low.z || min.z > high.z) continue;
                expected.push_back(other->key());
                expect(std::abs(other->key().level - node->key().level) <= 1, "Unbalanced face, edge or corner");
            }
            std::sort(expected.begin(), expected.end());
            std::vector<TerrainNodeKey> found;
            for (const auto& neighbor : seams.neighbors) found.push_back(neighbor.key);
            expect(found == expected, "Indexed contacts match exhaustive voxel bounds in sparse and complete cuts");
        }
    }

    TerrainRenderSet cut;
    auto* parent = octree.ensureNode(TerrainNodeKey(1, 0, 0, 0));
    auto* child = octree.ensureNode(parent->key().child(0).child(1));
    auto* sibling = octree.ensureNode(parent->key().child(2));
    expect(cut.addNode(child) && cut.addNode(sibling) && !cut.addNode(parent), "Descendants block a coarser leaf");
    cut.removeNode(child->key());
    expect(!cut.addNode(parent), "The remaining descendant still blocks its parent");
    cut.removeNode(sibling->key());
    expect(cut.addNode(parent) && !cut.addNode(child), "Only the final removal frees the parent");
}

void testDiagonalBalance()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(128,128,128,16,1,vec3(0,0,0));
    TerrainOctree octree(config);
    const TerrainNodeKey coarse(1,0,0,0), fine(2,2,2,2);
    octree.renderSet().addNode(octree.ensureNode(coarse));
    octree.renderSet().addNode(octree.ensureNode(fine));
    TerrainLodContext context;
    expect(octree.refineRenderNode(fine,context),"Refine diagonal fine node");
    expect(!octree.renderSet().contains(coarse),"2:1 balancing must include corner contacts");
    for (auto* node : octree.renderSet().nodes())
    {
        const auto seams = makeTerrainMeshSeams(octree,octree.renderSet(),*node);
        for (const auto& neighbor : seams.neighbors)
        {
            expect(std::abs(node->key().level-neighbor.key.level)<=1,"Every touching leaf pair must obey 2:1 balance");
        }
    }
}

void testDiagonalSeamIdentity()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(128,128,128,16,1,vec3(0,0,0));
    TerrainOctree octree(config);
    TerrainMeshCache cache;
    auto* node = octree.ensureNode(TerrainNodeKey(2,1,1,1));
    auto* diagonal = octree.ensureNode(TerrainNodeKey(2,2,2,2));
    octree.renderSet().addNode(node);
    octree.renderSet().addNode(diagonal);
    const auto before = makeTerrainMeshSeams(octree,octree.renderSet(),*node);
    auto request = cache.makeRequest(*node,config,before);
    cache.markRequested(request);
    cache.storeReady(request,std::make_unique<Mesh>());
    TerrainLodContext context;
    expect(octree.refineRenderNode(diagonal->key(),context),"Refine a corner-only neighbor");
    const auto after = makeTerrainMeshSeams(octree,octree.renderSet(),*node);
    expect(before.faces == after.faces,"A diagonal LOD change leaves the six face modes unchanged");
    expect(before != after,"Seam identity must include diagonal LOD changes");
    expect(!cache.hasFreshReadyMesh(node->key(),after),"A diagonal LOD change must rebuild the old mesh");
}

void testAtomicMeshCommit()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(64, 64, 64, 16, 1, vec3(0,0,0));
    TerrainOctree octree(config);
    TerrainMeshCache cache;
    TerrainRenderSet target;
    auto* parent = octree.ensureNode(TerrainNodeKey(1,0,0,0));
    auto parentRequest = cache.makeRequest(*parent, config);
    cache.markRequested(parentRequest);
    cache.storeReady(parentRequest, std::make_unique<Mesh>());
    Mesh* parentMesh = cache.find(parent->key())->mesh.get();
    for (int i = 0; i < 8; ++i)
    {
        target.addNode(octree.ensureNode(parent->key().child(i)));
    }
    for (int i = 0; i < 8; ++i)
    {
        auto request = cache.makeRequest(*target.nodes()[i], config);
        cache.markRequested(request);
        expect(cache.storePending(request, std::make_unique<Mesh>()), "Stage child mesh");
        if (i < 7)
        {
            expect(!cache.commitReadyMeshes(target), "Incomplete child cut must not publish any meshes");
            expect(cache.find(target.nodes()[0]->key())->mesh == nullptr, "First ready child must remain pending");
            expect(cache.find(parent->key())->mesh.get() == parentMesh, "Parent mesh must remain alive");
        }
    }
    expect(cache.commitReadyMeshes(target), "Complete child cut must publish together, including empty meshes");
    Mesh* previous = cache.find(target.nodes()[0]->key())->mesh.get();
    auto replacement = cache.makeRequest(*target.nodes()[0], config);
    cache.markRequested(replacement);
    cache.storePending(replacement, std::make_unique<Mesh>());
    cache.invalidate(target.nodes()[1]->key());
    expect(!cache.commitReadyMeshes(target), "Dirty seam neighbor must block a replacement cut");
    expect(cache.find(target.nodes()[0]->key())->mesh.get() == previous, "Pending seam rebuild must retain the displayed mesh");
    previous->addVertex(VertexData(vec3(17,23,29)));
    const auto neighborRequest = cache.makeRequest(*target.nodes()[1],config);
    cache.markRequested(neighborRequest);
    cache.storePending(neighborRequest,std::make_unique<Mesh>());
    expect(cache.commitReadyMeshes(target),"Finished seam replacements must commit together");
    expect(previous->m_vertices.size()==1 && previous->m_vertices[0].m_pos.x==17,
        "Replaced meshes must stay alive until old drawables are detached");
    cache.releaseRetiredMeshes();

    cache.invalidate(target.nodes()[0]->key());
    expect(!cache.storePending(replacement, std::make_unique<Mesh>()), "Reject a stale result after editing");
    expect(cache.find(target.nodes()[0]->key())->pendingMesh == nullptr, "Editing must discard pending results");
}

void testOverviewCoverage()
{
    const TerrainOctreeConfig config = TerrainOctreeConfig::fromVoxelDomain(512,128,512,16,1,vec3(0,0,0));
    TerrainOctree octree(config);
    TerrainLodContext context;
    context.viewerPosition = vec3(64,200,64);
    context.maxViewDistance = 200;
    octree.update(context);
    auto covers = [&](const vec3i& point)
    {
        const auto& nodes = octree.renderSet().nodes();
        return std::any_of(nodes.begin(), nodes.end(), [&](TerrainOctreeNode* node)
        {
            return node->region().containsCell(point);
        });
    };
    expect(!covers(vec3i(500,10,500)), "Distance-limited views may unload distant terrain");
    context.keepDistantTerrain = true;
    octree.update(context);
    for (int x = 0; x < 512; x += 16)
    {
        for (int z = 0; z < 512; z += 16)
        {
            expect(covers(vec3i(x,10,z)), "Keep the ground covered throughout the overview");
        }
    }
    for (TerrainOctreeNode* node : octree.renderSet().nodes())
    {
        expect(node->region().voxelMin.y < config.domainSize.y, "Skip octree padding above the map");
    }
}

void testLocalHandoffs()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(128,128,128,16,1,vec3());
    TerrainOctree octree(config);
    TerrainMeshCache cache;
    TerrainRenderSet active, target;
    auto build = [&](TerrainOctreeNode* node, const TerrainMeshSeamSet& seams = {})
    {
        auto request = cache.makeRequest(*node, config, seams);
        cache.markRequested(request);
        cache.storePending(request, std::make_unique<Mesh>());
        node->setDirty(false);
    };
    auto publish = [&] {
        cache.publishReadyMeshes(target, std::vector<TerrainMeshSeamSet>(target.size()), active);
    };
    auto* a = octree.ensureNode(TerrainNodeKey(1,0,0,0));
    auto* b = octree.ensureNode(TerrainNodeKey(1,1,0,0));
    auto* far = octree.ensureNode(TerrainNodeKey(1,1,1,1));
    target.addNode(a);
    target.addNode(b);
    target.addNode(far);
    build(a);
    publish();
    expect(active.size() == 1 && active.contains(a->key()), "Cold start shows a ready leaf immediately");
    build(b);
    publish();

    target.clear();
    std::vector<TerrainOctreeNode*> leaves;
    for (int i = 0; i < 8; ++i)
    {
        auto key = a->key().child(i);
        if (i == 7)
        {
            for (int j = 0; j < 8; ++j) leaves.push_back(octree.ensureNode(key.child(j)));
        }
        else leaves.push_back(octree.ensureNode(key));
        target.addNode(octree.ensureNode(b->key().child(i)));
    }
    for (auto* leaf : leaves) target.addNode(leaf);
    target.addNode(far);
    for (size_t i = 0; i + 1 < leaves.size(); ++i) build(leaves[i]);
    TerrainMeshSeamSet staleSeams;
    staleSeams.faces[0].mode = TerrainMeshSeamMode::Boundary;
    build(leaves.back(), staleSeams);
    build(far);
    publish();
    expect(active.size() == 3 && active.contains(a->key()) && active.contains(b->key())
        && active.contains(far->key()), "Hold a parent while its mixed-depth replacements load; publish unrelated space");
    build(leaves.back());
    publish();
    expect(!active.contains(a->key()) && active.contains(b->key()) && active.size() == leaves.size()+2,
        "One branch refines without waiting for another, including known empty leaves");

    target.clear();
    target.addNode(a);
    cache.invalidate(a->key());
    publish();
    expect(active.size() == leaves.size(), "Keep all descendants while coarsening; evict out-of-view branches");
    // The camera reverses while the coarse replacement is still unavailable.
    target.clear();
    for (auto* leaf : leaves) target.addNode(leaf);
    build(a);
    publish();
    expect(active.size() == leaves.size() && !active.contains(a->key()), "Ignore an obsolete parent after retargeting");
    target.clear();
    target.addNode(a);
    publish();
    expect(active.size() == 1 && active.contains(a->key()), "A ready parent replaces all displayed descendants");
    Mesh* displayed = cache.find(a->key())->mesh.get();
    cache.invalidate(a->key());
    publish();
    expect(active.contains(a->key()) && cache.find(a->key())->mesh.get() == displayed, "Keep displayed dirty geometry");
    build(a);
    publish();
    expect(cache.find(a->key())->mesh.get() != displayed && active.size() == 1, "Refresh an edited leaf in place");
}

}

int main()
{
    tzw::EngineDef::isUseVulkan = true;
    MapFixture mapFixture;
    testTerrainTypes(mapFixture);
    testCurvedSeams(mapFixture);
    testCompatiblePlane(mapFixture);
    testZeroGradient(mapFixture);
    testEditRechecksCompatibility(mapFixture);
    testEditFootprint();
    testSurfaceBrushes(mapFixture);
    testMixedCut(mapFixture);
    testClosedCurvedCut(mapFixture);
    testDiagonalCompatibility(mapFixture);
    testTerrainNeighborLookup();
    testDiagonalBalance();
    testDiagonalSeamIdentity();
    testStreamingSeams(mapFixture);
    testOverviewCoverage();
    testAtomicMeshCommit();
    testLocalHandoffs();
    return failures == 0 ? 0 : 1;
}
